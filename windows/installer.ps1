param([Parameter(Mandatory=$true)][string]$Executable,[Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference='Stop'
$exe=Get-Item -LiteralPath $Executable
$dest=[IO.Path]::GetFullPath($Output)
if(Test-Path -LiteralPath $dest){throw "Output exists"}
$dir=Join-Path ([IO.Path]::GetDirectoryName($dest)) 'pkg'
New-Item -ItemType Directory -Force $dir | Out-Null
$source=Split-Path $PSScriptRoot
$files=@($exe,(Get-Item "$source/LICENSE"),(Get-Item "$source/THIRD-PARTY-NOTICES.txt"))
$ddf=@('.OPTION EXPLICIT','.Set CabinetNameTemplate=tandem.cab','.Set DiskDirectoryTemplate=.','.Set Cabinet=on','.Set Compress=on','.Set CompressionType=MSZIP')
for($i=0;$i -lt $files.Count;$i++){$ddf+='"'+$files[$i].FullName+'" f'+$i}
$ddf | Set-Content "$dir/files.ddf" -Encoding ascii
Push-Location $dir
try{makecab.exe /F files.ddf | Out-Null;if($LASTEXITCODE){throw 'cabinet build failed'}}finally{Pop-Location}
$wi=New-Object -ComObject WindowsInstaller.Installer
$db=$wi.OpenDatabase($dest,3)
function Add-Table($name,$cols,$types,$key,[string[]]$rows){
 $data=@($cols,$types,"$name|$key")+$rows
 $data.Replace('|',"`t") | Set-Content "$dir/$name.idt" -Encoding ascii
 try{$db.Import($dir,"$name.idt")}catch{throw "$name $($_.Exception.Message)"}
}
Add-Table Property 'Property|Value' 's72|l0' Property @(
'ProductCode|{623AB511-9A0D-407E-8877-3DC54A902481}','ProductName|Tandem','Manufacturer|Tandem contributors','ProductVersion|0.2.1','ProductLanguage|1033','UpgradeCode|{68172A13-D0D0-4D49-8B4F-CCCC11231011}','ARPNOMODIFY|1','ARPURLINFOABOUT|https://github.com/bmukhiil/tandem','ARPPRODUCTICON|tandem.ico','InstallScope|perUser')
Add-Table Directory 'Directory|Directory_Parent|DefaultDir' 's72|S72|l255' Directory @('TARGETDIR||SourceDir','LocalAppDataFolder|TARGETDIR|.','APPS|LocalAppDataFolder|Programs','INSTALLDIR|APPS|Tandem','ProgramMenuFolder|TARGETDIR|.')
Add-Table Component 'Component|ComponentId|Directory_|Attributes|Condition|KeyPath' 's72|S38|s72|i2|S255|S72' Component @('Core|{CA1F5068-824F-42CC-A5D3-3195AC8A175D}|INSTALLDIR|4||Installed')
Add-Table Feature 'Feature|Feature_Parent|Title|Description|Display|Level|Directory_|Attributes' 's38|S38|L64|L255|I2|i2|S72|i2' Feature @('App||Tandem||1|1|INSTALLDIR|0')
Add-Table FeatureComponents 'Feature_|Component_' 's38|s72' 'Feature_|Component_' @('App|Core')
Add-Table File 'File|Component_|FileName|FileSize|Version|Language|Attributes|Sequence' 's72|s72|l255|i4|S72|S20|I2|i4' File @(
"f0|Core|Tandem.exe|$($exe.Length)|0.2.1.0|1033|512|1","f1|Core|LICENSE|$($files[1].Length)|||512|2","f2|Core|NOTICES.TXT|$($files[2].Length)|||512|3")
Add-Table Registry 'Registry|Root|Key|Name|Value|Component_' 's72|i2|l255|L255|L0|s72' Registry @('Installed|1|Software\Tandem|Installed|[ProductVersion]|Core')
Add-Table Media 'DiskId|LastSequence|DiskPrompt|Cabinet|VolumeLabel|Source' 'i2|i4|L64|S255|S32|S72' DiskId @('1|3||#tandem.cab||')
Add-Table Shortcut 'Shortcut|Directory_|Name|Component_|Target|Arguments|Description|Hotkey|Icon_|IconIndex|ShowCmd|WkDir' 's72|s72|l128|s72|s72|S255|L255|I2|S72|I2|I2|S72' Shortcut @('Tandem|ProgramMenuFolder|Tandem|Core|[#f0]|--show|Switch keyboard and mouse together||tandem.ico|0|1|INSTALLDIR')
Add-Table InstallExecuteSequence 'Action|Condition|Sequence' 's72|S255|I2' Action @('CostInitialize||800','FileCost||900','CostFinalize||1000','InstallValidate||1400','InstallInitialize||1500','ProcessComponents||1600','UnpublishFeatures||1800','RemoveRegistryValues||2600','RemoveShortcuts||3200','RemoveFiles||3500','InstallFiles||4000','CreateShortcuts||4500','WriteRegistryValues||5000','RegisterUser||6000','RegisterProduct||6100','PublishFeatures||6300','PublishProduct||6400','InstallFinalize||6600')
function Edit-Database($sql,$rec){$view=$db.OpenView($sql);$view.Execute($rec);$view.Close()}
Edit-Database 'CREATE TABLE `Icon` (`Name` CHAR(72) NOT NULL, `Data` OBJECT NOT NULL PRIMARY KEY `Name`)' $null
foreach($entry in @(@('_Streams','tandem.cab',"$dir/tandem.cab"),@('Icon','tandem.ico',"$PSScriptRoot/tandem.ico"))){
 $rec=$wi.CreateRecord(2);$rec.StringData(1)=$entry[1];$rec.SetStream(2,$entry[2])
 Edit-Database ('INSERT INTO `'+$entry[0]+'` (`Name`,`Data`) VALUES (?,?)') $rec
}
$summary=$db.SummaryInformation(8)
$summary.Property(2)='Installation Database'
$summary.Property(3)='Tandem'
$summary.Property(4)='Tandem contributors'
$summary.Property(7)='x64;1033'
$summary.Property(9)='{'+[guid]::NewGuid().ToString().ToUpper()+'}'
$summary.Property(14)=500
$summary.Property(15)=10
$summary.Persist()
$db.Commit()
