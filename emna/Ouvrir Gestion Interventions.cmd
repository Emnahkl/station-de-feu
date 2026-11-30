@echo off
setlocal
set "TNS_ADMIN=%~dp0Application\oracle-net"
start "" "%~dp0Application\GestionInterventions.exe"
