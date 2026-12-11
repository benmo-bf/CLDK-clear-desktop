param(
    [Parameter(Mandatory = $true)][string]$Destination,
    [string]$NodePath = 'C:\Program Files\nodejs\node.exe',
    [string]$LogDirectory = '',
    [switch]$DependenciesOnly
)
$ErrorActionPreference = 'Stop'
# Windows PowerShell 5.1 turns native stderr into a terminating error when all
# streams are redirected under Stop. npm writes deprecation warnings there.
function Invoke-LoggedNode {
    param([string[]]$ArgumentList, [string]$Log)
    $previous = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        & $NodePath @ArgumentList *> $Log
        return $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $previous
    }
}
$sourceRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$repositoryRoot = Split-Path -Parent $sourceRoot
$runtimeRoot = Join-Path $sourceRoot 'music-runtime'
$stage = [IO.Path]::GetFullPath($Destination)
if (-not $LogDirectory) { $LogDirectory = Join-Path $repositoryRoot 'build-artifacts\music-folia-six' }
$evidenceRoot = [IO.Path]::GetFullPath($LogDirectory)
New-Item -ItemType Directory -Force -Path $evidenceRoot | Out-Null
if ((Test-Path -LiteralPath $stage) -and @(Get-ChildItem -LiteralPath $stage -Force).Count -gt 0) {
    throw 'Destination is not empty. Choose a new stage directory; no files were removed.'
}
if (-not (Test-Path -LiteralPath $NodePath -PathType Leaf)) { throw 'Node.js 24.15.0 is required.' }
$nodeVersion = (& $NodePath --version).Trim()
if ($nodeVersion -ne 'v24.15.0') { throw "Expected Node v24.15.0, found $nodeVersion" }
$nodeChecksums = Join-Path $evidenceRoot 'node-v24.15.0-SHASUMS256.txt'
Invoke-WebRequest -Uri 'https://nodejs.org/dist/v24.15.0/SHASUMS256.txt' -OutFile $nodeChecksums
$nodeLine = Get-Content -LiteralPath $nodeChecksums | Where-Object { $_ -match '  win-x64/node.exe$' }
if (@($nodeLine).Count -ne 1) { throw 'Official Node checksum is missing or ambiguous.' }
$nodeHash = (Get-FileHash -LiteralPath $NodePath -Algorithm SHA256).Hash
if ($nodeLine.Substring(0, 64) -ine $nodeHash) { throw 'Installed Node differs from the official Windows x64 binary.' }
$nodeLicense = Join-Path $evidenceRoot 'NODE-v24.15.0-LICENSE.txt'
Invoke-WebRequest -Uri 'https://raw.githubusercontent.com/nodejs/node/v24.15.0/LICENSE' -OutFile $nodeLicense

$npmCli = Join-Path (Split-Path -Parent $NodePath) 'node_modules\npm\bin\npm-cli.js'
if (-not (Test-Path -LiteralPath $npmCli)) { throw 'Node npm CLI is required for locked production dependency staging.' }
$dependencyRoot = Join-Path $evidenceRoot 'production-dependencies'
New-Item -ItemType Directory -Force -Path $dependencyRoot | Out-Null
Copy-Item -LiteralPath (Join-Path $runtimeRoot 'package.json'),(Join-Path $runtimeRoot 'package-lock.json') -Destination $dependencyRoot -Force
$lockHash = (Get-FileHash -LiteralPath (Join-Path $runtimeRoot 'package-lock.json')).Hash
$receipt = Join-Path $dependencyRoot 'dependency-receipt.json'
$reuse = $false
if (Test-Path -LiteralPath $receipt) {
    $previous = Get-Content -LiteralPath $receipt -Raw | ConvertFrom-Json
    $reuse = $previous.lockHash -eq $lockHash -and (Test-Path -LiteralPath (Join-Path $dependencyRoot 'node_modules\@koromix\koffi-win32-x64\package.json'))
}
if (-not $reuse) {
    $npmCode = Invoke-LoggedNode -ArgumentList @($npmCli, 'ci', '--prefix', $dependencyRoot, '--omit=dev', '--ignore-scripts', '--no-audit', '--no-fund') -Log (Join-Path $evidenceRoot 'npm-production-stage.log')
    if ($npmCode -ne 0) { Get-Content -LiteralPath (Join-Path $evidenceRoot 'npm-production-stage.log') -Tail 35; throw 'Locked production dependency install failed.' }
    @{ lockHash = $lockHash; nodeVersion = $nodeVersion } | ConvertTo-Json | Set-Content -LiteralPath $receipt -Encoding utf8
}

if ($DependenciesOnly) { Write-Output 'FOLIA_RUNTIME_DEPENDENCIES_READY'; exit 0 }
$buildDependencyRoot = Join-Path $evidenceRoot 'provider-build-dependencies'
New-Item -ItemType Directory -Force -Path $buildDependencyRoot | Out-Null
Copy-Item -LiteralPath (Join-Path $runtimeRoot 'package.json'),(Join-Path $runtimeRoot 'package-lock.json') -Destination $buildDependencyRoot -Force
$buildReceipt = Join-Path $buildDependencyRoot 'dependency-receipt.json'
$buildEsbuild = Join-Path $buildDependencyRoot 'node_modules\esbuild'
$buildReuse = $false
if (Test-Path -LiteralPath $buildReceipt) {
    $previousBuild = Get-Content -LiteralPath $buildReceipt -Raw | ConvertFrom-Json
    $buildReuse = $previousBuild.lockHash -eq $lockHash -and
        (Test-Path -LiteralPath (Join-Path $buildEsbuild 'package.json')) -and
        (Test-Path -LiteralPath (Join-Path $buildDependencyRoot 'node_modules\@neteasecloudmusicapienhanced\api\package.json'))
}
if (-not $buildReuse) {
    $buildNpmCode = Invoke-LoggedNode -ArgumentList @($npmCli, 'ci', '--prefix', $buildDependencyRoot, '--ignore-scripts', '--no-audit', '--no-fund') -Log (Join-Path $evidenceRoot 'provider-build-dependencies.log')
    if ($buildNpmCode -ne 0) { Get-Content -LiteralPath (Join-Path $evidenceRoot 'provider-build-dependencies.log') -Tail 35; throw 'Locked provider build dependency install failed.' }
    @{ lockHash = $lockHash; nodeVersion = $nodeVersion } | ConvertTo-Json | Set-Content -LiteralPath $buildReceipt -Encoding utf8
}
$buildEsbuildVersion = (Get-Content -LiteralPath (Join-Path $buildEsbuild 'package.json') -Raw | ConvertFrom-Json).version
$expectedEsbuildVersion = (Get-Content -LiteralPath (Join-Path $runtimeRoot 'package.json') -Raw | ConvertFrom-Json).devDependencies.esbuild
if ($buildEsbuildVersion -ne $expectedEsbuildVersion) { throw "Expected locked esbuild $expectedEsbuildVersion, found $buildEsbuildVersion" }
$previousEsbuildPath = $env:LUME_ESBUILD_PATH
$previousProviderNodeModules = $env:LUME_PROVIDER_NODE_MODULES
$env:LUME_ESBUILD_PATH = $buildEsbuild
$env:LUME_PROVIDER_NODE_MODULES = Join-Path $buildDependencyRoot 'node_modules'
try {
    $providerCode = Invoke-LoggedNode -ArgumentList @((Join-Path $runtimeRoot 'provider\build.cjs')) -Log (Join-Path $evidenceRoot 'provider-build.log')
} finally {
    if ($null -eq $previousEsbuildPath) { Remove-Item Env:\LUME_ESBUILD_PATH -ErrorAction SilentlyContinue }
    else { $env:LUME_ESBUILD_PATH = $previousEsbuildPath }
    if ($null -eq $previousProviderNodeModules) { Remove-Item Env:\LUME_PROVIDER_NODE_MODULES -ErrorAction SilentlyContinue }
    else { $env:LUME_PROVIDER_NODE_MODULES = $previousProviderNodeModules }
}
if ($providerCode -ne 0) { throw 'Provider bundle build failed.' }
$stageCode = Invoke-LoggedNode -ArgumentList @((Join-Path $PSScriptRoot 'stage-folia-runtime.cjs'), $runtimeRoot, $stage, $dependencyRoot, $NodePath, $nodeLicense) -Log (Join-Path $evidenceRoot 'runtime-stage.log')
if ($stageCode -ne 0) { Get-Content -LiteralPath (Join-Path $evidenceRoot 'runtime-stage.log') -Tail 35; throw 'Runtime assembly failed.' }
$verifyCode = Invoke-LoggedNode -ArgumentList @((Join-Path $PSScriptRoot 'verify-folia-runtime.cjs'), $runtimeRoot, $stage) -Log (Join-Path $evidenceRoot 'runtime-verification.json')
if ($verifyCode -ne 0) { Get-Content -LiteralPath (Join-Path $evidenceRoot 'runtime-verification.json') -Tail 25; throw 'Runtime payload or source verification failed.' }
$inventory = Get-Content -LiteralPath (Join-Path $stage 'runtime-inventory.json') -Raw | ConvertFrom-Json
Write-Output ("FOLIA_RUNTIME_STAGE_OK files={0} packages={1} nodeSha256={2}" -f $inventory.files.Count,$inventory.packages.Count,$nodeHash)
