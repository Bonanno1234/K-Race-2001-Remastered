@echo off
chcp 65001 >nul
echo ============================================================
echo   K-RACE 2001 REMASTER — NINTENDO SWITCH BUILDER (VI + EN)
echo   Pure libnx (1000Hz Sound IRQ, Native 48kHz) — By Bonano
echo ============================================================
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$env:DEVKITPRO='C:/devkitPro'; $dkp='C:\devkitPro'; $gcc=\"$dkp\devkitA64\bin\aarch64-none-elf-gcc.exe\"; $nacp=\"$dkp\tools\bin\nacptool.exe\"; $elf2nro=\"$dkp\tools\bin\elf2nro.exe\"; " ^
  "$arch=@('-march=armv8-a+crc+crypto','-mtune=cortex-a57','-mtp=soft','-fPIE'); " ^
  "$cflags=@('-g','-Wall','-Wextra','-O2','-ffunction-sections','-D__SWITCH__','-Isrc',\"-I$dkp\libnx\include\")+$arch; " ^
  "$ldflags=@(\"-specs=$dkp\libnx\switch.specs\",'-g')+$arch+@(\"-L$dkp\libnx\lib\"); " ^
  "$srcs=@('src\z80.c','src\ay8910.c','src\lzhuf.c','src\krace_hw.c','src\main_switch.c'); " ^
  "foreach($m in @('vi','en')){ $b=\"build_$m\"; New-Item -ItemType Directory -Force -Path $b|Out-Null; " ^
  "if($m -eq 'vi'){$t='K-Race_2001_VietHoa_NX';$ti='K-Race 2001 Viet Hoa';$ic='icon_vi.jpg';$rf='romfs_vi'}else{$t='K-Race_2001_English_NX';$ti='K-Race 2001 Remaster';$ic='icon_en.jpg';$rf='romfs_en'}; " ^
  "$objs=@(); foreach($s in $srcs){$o=Join-Path $b ([IO.Path]::GetFileNameWithoutExtension($s)+'.o'); & $gcc @cflags -c $s -o $o; if($LASTEXITCODE -ne 0){exit 1}; $objs+=$o}; " ^
  "& $gcc @ldflags @objs -lnx -lm -o \"$b\$t.elf\"; if($LASTEXITCODE -ne 0){exit 1}; " ^
  "& $nacp --create $ti 'Bonano' '1.1.0' \"$b\$t.nacp\"; if($LASTEXITCODE -ne 0){exit 1}; " ^
  "& $elf2nro \"$b\$t.elf\" \"$t.nro\" \"--icon=$ic\" \"--nacp=$b\$t.nacp\" \"--romfsdir=$rf\"; if($LASTEXITCODE -ne 0){exit 1}; " ^
  "Write-Host \"[OK] $t.nro\" }"
pause
