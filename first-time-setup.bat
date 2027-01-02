call pull-externals.bat
if errorlevel 1 exit /b 1
call generate-property-maps.bat
call generate-proto.bat
pause
