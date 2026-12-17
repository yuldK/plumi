[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$source = Join-Path $root 'docs\wiki'
$output = Join-Path $root 'build'
$null = New-Item -Path $output -ItemType Directory -Force
$wikiUrl = 'https://github.com/yuldk/plumi/wiki'
$imageUrl = 'https://raw.githubusercontent.com/wiki/yuldk/plumi'
$utf8 = [Text.UTF8Encoding]::new($false, $true)

# 저장소에서는 상대 링크를 사용한다. 내보낸 페이지에서만 Wiki의 페이지 URL과 이미지 URL로 바꾼다.
$pages = [ordered]@{}
$images = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
foreach ($page in Get-ChildItem -LiteralPath $source -File -Filter '*.md' | Sort-Object Name)
{
    $markdown = [IO.File]::ReadAllText($page.FullName, $utf8)
    $pages[$page.Name] = [regex]::Replace($markdown, '\]\((?<path>[^)]+)\)', {
        param($match)
        $target = $match.Groups['path'].Value
        if ($target -match '^https://')
        {
            return $match.Value
        }
        if ($target -cmatch '^[A-Za-z0-9_-]+\.md$')
        {
            $url = "$wikiUrl/$([IO.Path]::GetFileNameWithoutExtension($target))"
        }
        elseif ($target -cmatch '^images/(ko|en)/[a-z0-9-]+\.png$')
        {
            $null = $images.Add($target)
            $url = "$imageUrl/$target"
        }
        else
        {
            throw "Unsupported Wiki link in $($page.Name) => $target"
        }
        $file = Get-Item -LiteralPath (Join-Path $source $target) -ErrorAction Stop
        if ($file.PSIsContainer -or $file.Name -cne [IO.Path]::GetFileName($target))
        {
            throw "Invalid Wiki link in $($page.Name) => $target"
        }
        return "]($url)"
    })
}

if (!$pages.Contains('Home.md') -or !$pages.Contains('_Sidebar.md') -or $images.Count -eq 0)
{
    throw 'The Wiki must include Home.md, _Sidebar.md and screenshots.'
}

# 현재 문서에서 참조하는 이미지만 담아 이전 촬영본이나 작업 파일이 섞이지 않게 한다.
$buffer = [IO.MemoryStream]::new()
try
{
    $zip = [IO.Compression.ZipArchive]::new($buffer, [IO.Compression.ZipArchiveMode]::Create, $true)
    try
    {
        foreach ($page in $pages.GetEnumerator())
        {
            $entry = $zip.CreateEntry($page.Key)
            $writer = [IO.StreamWriter]::new($entry.Open(), $utf8)
            try
            {
                $writer.Write($page.Value)
            }
            finally
            {
                $writer.Dispose()
            }
        }
        foreach ($path in $images | Sort-Object)
        {
            $null = [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, (Join-Path $source $path), $path)
        }
    }
    finally
    {
        $zip.Dispose()
    }
    $destination = Join-Path $output 'plumi-wiki.zip'
    [IO.File]::WriteAllBytes($destination, $buffer.ToArray())
    Write-Output "build/plumi-wiki.zip ($($pages.Count) pages, $($images.Count) images)"
}
finally
{
    $buffer.Dispose()
}
