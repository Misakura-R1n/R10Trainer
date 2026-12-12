param(
    [Parameter(Mandatory)]$PortableIdentity,
    [Parameter(Mandatory)][object[]]$Versions,
    [Parameter(Mandatory)][string]$BridgeDllHash
)
$recipes = switch ($PortableIdentity.schema) {
    1 { $PortableIdentity }
    2 { $PortableIdentity.profiles }
    default { throw 'Unsupported component recipe schema.' }
}
$seen = @{}
$profiles = foreach ($recipe in $recipes) {
    $matched = $Versions | Where-Object sourceSha256 -EQ $recipe.sourceSha256
    if (-not $matched -or $recipe.schema -ne 1 -or $recipe.dllSha256 -ne $BridgeDllHash -or
        $recipe.exeSha256 -ne $matched.exeSha256 -or $recipe.sourcePlainSha256 -ne $matched.sourcePlainSha256 -or
        $recipe.targetPlainSha256 -ne $matched.targetPlainSha256 -or $recipe.targetPlainLength -ne $matched.targetPlainLength) {
        throw 'Component recipe, game identity or DLL mismatch. Rebuild with -Bridge.'
    }
    if ($seen.ContainsKey($matched.id)) { throw "Duplicate player package profile: $($matched.id)" }
    if ($recipe.edits -isnot [array] -or $recipe.edits.Count -eq 0) { throw "Missing component edits: $($matched.id)" }
    $seen[$matched.id] = $true
    [ordered]@{ id=$matched.id; exeSha256=$matched.exeSha256; originalAinSha256=$matched.sourceSha256; ainPlainSha256=$matched.targetPlainSha256 }
}
$missing = @($Versions | Where-Object { -not $seen.ContainsKey($_.id) } | ForEach-Object id)
if ($missing.Count) { throw "Incomplete player package. Missing profiles: $($missing -join ', '). Rebuild with all supported AINs." }
$profiles
