$sxml = Join-Path $env:LOCALAPPDATA "sersif-board\settings.xml"
if (-not (Test-Path $sxml)) { exit 0 }

$palettePath = Join-Path $PSScriptRoot "build\install\share\sersif-board\palettes\sersif-board.gpl"
$c = [System.IO.File]::ReadAllText($sxml, [System.Text.UTF8Encoding]::new($false))
$c = $c -replace '<property name="showSidebar" value="[^"]*"/>', '<property name="showSidebar" value="true"/>'
$c = $c -replace '<property name="sidebarWidth" value="[^"]*"/>', '<property name="sidebarWidth" value="124"/>'
if ($c -match '<property name="sersifTheme" value="dark"/>') {
    $c = $c -replace '<property name="sersifTheme" value="dark"/>', '<property name="sersifTheme" value="eclipse"/>'
    $c = $c -replace '<property name="selectionBorderColor" value="[^"]*"/>', '<property name="selectionBorderColor" value="4278290937"/>'
    $c = $c -replace '<property name="backgroundColor" value="[^"]*"/>', '<property name="backgroundColor" value="4279508009"/>'
} elseif ($c -notmatch '<property name="sersifTheme" value="(eclipse|light|ocean|forest|sand|lavender)"/>') {
    $c = $c -replace '<property name="sersifTheme" value="[^"]*"/>', '<property name="sersifTheme" value="eclipse"/>'
    $c = $c -replace '<property name="selectionBorderColor" value="[^"]*"/>', '<property name="selectionBorderColor" value="4278290937"/>'
    $c = $c -replace '<property name="backgroundColor" value="[^"]*"/>', '<property name="backgroundColor" value="4279508009"/>'
}
$c = $c -replace '<property name="iconTheme" value="iconsLucide"/>', '<property name="iconTheme" value="iconsEmoji"/>'
$c = $c -replace '<property name="selectedToolbar" value="(?:|Portrait|Sersif Studio Blackboard|All in|All Tools|Tablet mode|Right hand Note Taking|Toolbar Left|Toolbar Right|Floating Toolbox \(experimental\)|Empty Toolbar)"/>', '<property name="selectedToolbar" value="Sersif Board"/>'
$c = $c -replace '<property name="colorPalette" value="[^"]*"/>', ('<property name="colorPalette" value="' + $palettePath + '"/>')
$c = $c -replace '<property name="defaultViewModeAttributes" value="[^"]*"/>', '<property name="defaultViewModeAttributes" value="showMenubar,showToolbar,showSidebar"/>'
$c = $c -replace '<property name="pressureSensitivity" value="[^"]*"/>', '<property name="pressureSensitivity" value="true"/>'
$c = $c -replace '<property name="stabilizerAveragingMethod" value="[^"]*"/>', '<property name="stabilizerAveragingMethod" value="2"/>'
$c = $c -replace '<property name="stabilizerPreprocessor" value="[^"]*"/>', '<property name="stabilizerPreprocessor" value="0"/>'
$c = $c -replace '<property name="stabilizerBuffersize" value="[^"]*"/>', '<property name="stabilizerBuffersize" value="3"/>'
$c = $c -replace '<property name="stabilizerSigma" value="[^"]*"/>', '<property name="stabilizerSigma" value="0.65"/>'
$c = $c -replace '<property name="stabilizerDeadzoneRadius" value="[^"]*"/>', '<property name="stabilizerDeadzoneRadius" value="0.8"/>'
$c = $c -replace '<property name="stabilizerDrag" value="[^"]*"/>', '<property name="stabilizerDrag" value="0.3"/>'
$c = $c -replace '<property name="stabilizerMass" value="[^"]*"/>', '<property name="stabilizerMass" value="3.2"/>'
$c = $c -replace '<property name="stabilizerCuspDetection" value="[^"]*"/>', '<property name="stabilizerCuspDetection" value="true"/>'
$c = $c -replace '<property name="stabilizerFinalizeStroke" value="[^"]*"/>', '<property name="stabilizerFinalizeStroke" value="true"/>'
$c = $c -replace '<property name="pageTemplate" value="[^"]*"/>', '<property name="pageTemplate" value="xoj/template&#10;copyLastPageSize=false&#10;copyLastPageSettings=false&#10;size=841.889764x595.275591&#10;backgroundType=plain&#10;backgroundColor=#ffffff&#10;"/>'
[System.IO.File]::WriteAllText($sxml, $c, [System.Text.UTF8Encoding]::new($false))
$tini = Join-Path $env:LOCALAPPDATA "sersif-board\toolbar.ini"
if (Test-Path $tini) {
    $tc = [System.IO.File]::ReadAllText($tini, [System.Text.UTF8Encoding]::new($false))
    $tc = $tc.Replace("GOTO_BACK,GOTO_NEXT,", "").Replace(",GOTO_BACK,GOTO_NEXT", "")
    $tc = [regex]::Replace($tc, ',?Plugin::SERSIF_[A-Z0-9_]+', '')
    $tc = [regex]::Replace($tc, ',?\b(?:COMPASS|SETSQUARE|ROTATION_SNAPPING|GRID_SNAPPING)\b,?', ',')
    $tc = [regex]::Replace($tc, ',{2,}', ',')
    $tc = [regex]::Replace($tc, '(?:SEPARATOR,)+SEPARATOR', 'SEPARATOR')
    $tc = [regex]::Replace($tc, '(?m)^(toolbar[^=]*=)(?:SEPARATOR,?)+$', '$1')
    $tc = [regex]::Replace($tc, '(?m)^(toolbar[^=]*=),+', '$1')
    $tc = [regex]::Replace($tc, '(?m),+(\r?)$', '$1')
    [System.IO.File]::WriteAllText($tini, $tc, [System.Text.UTF8Encoding]::new($false))
}
