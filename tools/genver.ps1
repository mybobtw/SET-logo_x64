# Generate src\version.h. Version = timestamp YYYYMMDD_HHMMSS
$n = Get-Date
$s = $n.ToString('yyyyMMdd_HHmmss')
$num = '{0},{1},{2},{3}' -f $n.Year, ($n.Month*100+$n.Day), $n.Hour, ($n.Minute*100+$n.Second)
$out = Join-Path $PSScriptRoot '..\src\version.h'
"#define VER_STR `"$s`"`r`n#define VER_NUM $num" | Set-Content -Encoding ascii $out
$s
