@echo off
title Mise a jour GitHub - campagne-de-sensibilisation-finale
cd /d "%~dp0"
set BRANCHE=campagne-de-sensibilisation-finale
set LOG=%~dp0push_log.txt
echo Mise a jour de la branche %BRANCHE% > "%LOG%"
where git >nul 2>nul || (echo ***** Git introuvable ***** >> "%LOG%" & type "%LOG%" & pause & exit /b 1)

if exist .git rmdir /s /q .git
git init -b %BRANCHE% >> "%LOG%" 2>&1
git config user.name "Faouzene"
git config user.email "fawzen.hassine0esprit.tn"
git remote add origin https://github.com/Emnahkl/station-de-feu.git
echo Recuperation de la branche existante... >> "%LOG%"
git fetch --depth 1 origin %BRANCHE% >> "%LOG%" 2>&1 || goto erreur
rem La branche locale reprend le dernier commit de GitHub (les fichiers du dossier ne sont pas touches)
git update-ref refs/heads/%BRANCHE% FETCH_HEAD >> "%LOG%" 2>&1 || goto erreur
git add -A >> "%LOG%" 2>&1
rem Fichiers techniques ou remplaces : retires du depot (restent sur le disque)
git rm -q --cached --ignore-unmatch -- campagne_db.ini push_github.bat push_maj_github.bat push_log.txt message_commit.txt message_maj.txt connection.cpp connection.h sql/safestation_bd.sql sql/integration_zones_equipements.sql
git status --short >> "%LOG%" 2>&1
git commit -F message_maj.txt >> "%LOG%" 2>&1 || goto erreur
git push origin %BRANCHE% >> "%LOG%" 2>&1 || goto erreur
echo ===== TERMINE : branche %BRANCHE% mise a jour sur GitHub ===== >> "%LOG%"
type "%LOG%"
timeout /t 8
exit /b 0

:erreur
echo ***** ERREUR : dis a Claude "erreur push" (il lira push_log.txt) ***** >> "%LOG%"
type "%LOG%"
pause
exit /b 1
