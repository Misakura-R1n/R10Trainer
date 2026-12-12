param([Parameter(Mandatory)][object[]]$Versions)
$ErrorActionPreference = 'Stop'
$reader = Join-Path $PSScriptRoot '../scripts/get-player-package-profiles.ps1'
$dllHash = 'A' * 64
$recipes = @(foreach ($version in $Versions) {
    [pscustomobject]@{
        schema = 1
        sourceSha256 = $version.sourceSha256
        sourcePlainSha256 = $version.sourcePlainSha256
        targetPlainSha256 = $version.targetPlainSha256
        targetPlainLength = $version.targetPlainLength
        exeSha256 = $version.exeSha256
        dllSha256 = $dllHash
        edits = @(@{ offset = 0; remove = 1; data = 'AA==' })
    }
})
function Assert-Rejected($identity, [string]$reason) {
    try { $null = & $reader -PortableIdentity $identity -Versions $Versions -BridgeDllHash $dllHash }
    catch {
        if ($_.Exception.Message -notlike "*$reason*") { throw }
        return
    }
    throw "Player package profile check accepted an invalid recipe set ($reason)."
}
$complete = @(& $reader -PortableIdentity @{ schema = 2; profiles = $recipes } -Versions $Versions -BridgeDllHash $dllHash)
if (Compare-Object $Versions.id $complete.id) { throw 'Player package manifest does not match the supported versions.' }
Assert-Rejected $recipes[0] "Missing profiles: $($Versions[1].id)"
Assert-Rejected @{ schema = 2; profiles = @() } 'Missing profiles'
Assert-Rejected @{ schema = 2; profiles = $recipes + $recipes[0] } 'Duplicate player package profile'
$savedEdits = $recipes[0].edits
$recipes[0].edits = @()
Assert-Rejected @{ schema = 2; profiles = $recipes } 'Missing component edits'
$recipes[0].edits = $savedEdits
$recipes[0].dllSha256 = 'B' * 64
Assert-Rejected @{ schema = 2; profiles = $recipes } 'DLL mismatch'
Write-Output 'PASS player package profiles: complete manifest, single recipe, empty list, duplicate, empty edits and DLL mismatch'
