$ErrorActionPreference='Stop'
$tag=(Get-Content "$PSScriptRoot/release/version.txt" -Raw).Trim()
if($tag -cnotmatch '^v[0-9]+\.[0-9]+\.[0-9]+-preview\.[0-9]+$'){throw 'Bad preview tag'}
$file="NuanNuan-$tag.zip"
$p="$PSScriptRoot/release/$file"
if((Get-Content "$p.sha256" -Raw).Trim() -cne "$((Get-FileHash $p).Hash)  $file"){throw 'Bad SHA256'}
$guide=Get-Content "$PSScriptRoot/AI-DEPLOY.md" -Raw -Encoding utf8
$hash=(Get-FileHash $p).Hash
foreach($required in ("$"+"version = '$tag'"),("$"+"expected = '$hash'"),"releases/tag/$tag)"){
 if(!$guide.Contains($required)){throw "AI deployment guide is stale. Expected $required"}
}
$project='https://github.com/81OvO/ViceCity-NuanNuan'
foreach($doc in 'README.md','使用说明.txt','功能速查.md','AI-DEPLOY.md','MAINTAINING.md','docs/screenshots/README.md','src/README.md','src/Native/README.md','release/notes.md'){
 $text=Get-Content -LiteralPath "$PSScriptRoot/$doc" -Raw -Encoding utf8
 foreach($url in $project,"$project/releases"){
  if($text -cnotmatch ([regex]::Escape($url)+'(?=[\s)>]|$)')){throw "Missing GitHub link in $doc ($url)"}
 }
}
$zip=[IO.Compression.ZipFile]::OpenRead($p)
try{
 $all=@{}
 foreach($e in $zip.Entries){
  $n=$e.FullName
  if($n -match '(^/|\\|:|(^|/)\.{1,2}(/|$)|//|(^|/)(game-input|saves|cache|logs)(/|$)|(^|/)(vodka(-launcher)?\.exe|game_scarlett_master\.exe|viper_everyone_is_mandy\.dll|trainer\.asi|hello_engine\.asi|menu_demo\.asi|launcher-config\.json)$|\.(log|cfg|pdb|bak|tmp)$)' -or $all.ContainsKey($n)){throw "Invalid entry $n"}
  if($n -notmatch '^(NuanNuan\.exe|使用说明\.txt|功能速查\.md|SHA256SUMS\.txt|(Framework|Source|Studio)/.+)$'){throw "Unexpected file $n"}
  $stream=$e.Open()
  try{$all[$n]=(Get-FileHash -InputStream $stream).Hash}finally{$stream.Dispose()}
 }
 foreach($name in 'NuanNuan.exe','使用说明.txt','Studio/人物工作台/VodkaStudio.exe','Studio/人物版本/Studio/MandyLarpRuntime.dll','Studio/mods/MandyLarpRuntime.dll','Framework/ScriptHookVI.dll','Framework/1794606036.json','Framework/xinput1_4.dll','Framework/shvi_crash.exe','Source/ScriptHookVI/LICENSE','Source/Native/COPYING','Source/Native/runtime/source/runtime.c'){
  if(!$all.ContainsKey($name)){throw "Missing $name"}
 }
 . "$PSScriptRoot/tools/BundleInputs.ps1"
 $inputs=Get-BundleInputs
 if ($all.Count -ne ($inputs.Count+2)){throw 'Unexpected ZIP entries'}
 foreach($name in $inputs.Keys){if($all[$name] -cne $inputs[$name]){throw "Wrong or missing input $name"}}
 if ((Get-FileHash "$PSScriptRoot/LICENSE").Hash -cne $all['Source/COPYING']){throw 'License drift'}
 # A deployment contains two private copies of one Studio build.
 $runtimeHash=$all['Studio/mods/MandyLarpRuntime.dll']
 if($runtimeHash -cne $all['Studio/人物版本/Studio/MandyLarpRuntime.dll']){throw 'Studio archive differs from active runtime'}
 function Read-BundleText([string]$name){
   $reader=[IO.StreamReader]::new($zip.GetEntry($name).Open())
   try{return $reader.ReadToEnd()}finally{$reader.Dispose()}
 }
 if((Read-BundleText 'Studio/人物版本/roles.json' | ConvertFrom-Json).Studio -cne $runtimeHash){throw 'Studio build not registered'}
 if(!(Read-BundleText 'Studio/人物工作台/Palette.ps1').Contains('$studioPaletteHash = '''+$runtimeHash+'''')){throw 'Palette build differs from Studio'}
 $reader=[IO.StreamReader]::new($zip.GetEntry('SHA256SUMS.txt').Open())
 try{$all.Remove('SHA256SUMS.txt')
 while(!$reader.EndOfStream){
  $line=$reader.ReadLine()
  if($line -cnotmatch '^([0-9A-F]{64})  (.+)$' -or $all[$Matches[2]] -cne $Matches[1]){throw "Bad entry $line"}
  $all.Remove($Matches[2])
 }
 if($all.Count){throw "Unlisted entry"}
 }finally{$reader.Dispose()}
 "Verified $file ($($zip.Entries.Count) files)"
}finally{$zip.Dispose()}
