@echo off
title Push GitHub - campagne-de-sensibilisation-finale
cd /d "%~dp0"
set BRANCHE=campagne-de-sensibilisation-finale
set LOG=%~dp0push_log.txt
echo Push de la branche %BRANCHE% > "%LOG%"

where git >nul 2>nul || (echo ***** Git introuvable ***** >> "%LOG%" & type "%LOG%" & pause & exit /b 1)

if exist .git rmdir /s /q .git
git init -b %BRANCHE% >> "%LOG%" 2>&1
git config user.name "Faouzene"
git config user.email "fawzen.hassine0esprit.tn"
git remote add origin https://github.com/Emnahkl/station-de-feu.git
git add -A >> "%LOG%" 2>&1
git reset -q push_github.bat push_log.txt message_commit.txt
git commit -F message_commit.txt >> "%LOG%" 2>&1 || goto erreur

echo Une fenetre de connexion GitHub peut s'ouvrir : connecte-toi si elle apparait.
git push -u origin %BRANCHE% >> "%LOG%" 2>&1 || goto erreur
echo ===== TERMINE : branche %BRANCHE% envoyee sur GitHub ===== >> "%LOG%"
type "%LOG%"
timeout /t 8
exit /b 0

:erreur
echo ***** ERREUR : dis a Claude "erreur push" (il lira push_log.txt) ***** >> "%LOG%"
type "%LOG%"
pause
exit /b 1
