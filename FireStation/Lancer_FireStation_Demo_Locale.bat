@echo off
rem Fire Station sur la base de DEMONSTRATION locale (Oracle XE de ce PC, port 1522)
rem a utiliser pour la soutenance si la base commune (PC de Rayen) ne repond pas.
rem Preparer la base une fois : sql\demo_locale_1_creer_utilisateur.sql puis sql\demo_locale_2_copier_base.ps1
set FIRESTATION_HOTE=127.0.0.1
set FIRESTATION_PORT=1522
cd /d "%~dp0build\Desktop_Qt_6_7_3_MinGW_64_bit-Debug\debug"
start "" FireStation.exe
