@echo off
rem Lance Fire Station (version avec la barriere Arduino, compilee avec Qt 6.7.3)
rem Fermer d'abord le Moniteur serie d'Arduino IDE : COM3 ne peut servir qu'a un programme.
cd /d "%~dp0build\Desktop_Qt_6_7_3_MinGW_64_bit-Debug\debug"
start "" FireStation.exe
