# =====================================================================
#  Base de DEMONSTRATION locale (soutenance AA4) - etape 2
#  Copie le schema FIRESTATION de la base COMMUNE (100.84.12.30) vers
#  l'Oracle XE de ce PC (127.0.0.1:1522/XE), avec les outils Oracle exp / imp.
#  La base commune est seulement LUE (exp) : rien n'y est modifie.
#
#  Prerequis : etape 1 faite (utilisateur FIRESTATION cree en local)
#              et serveur commun joignable (PC de Rayen allume, Tailscale).
#  Lancement :  powershell -ExecutionPolicy Bypass -File demo_locale_2_copier_base.ps1
#  Option -Remplacer : vide d'abord le schema LOCAL avant de recopier.
# =====================================================================
param([switch]$Remplacer)

$ErrorActionPreference = 'Continue'   # exp/imp ecrivent sur stderr : ce n'est pas une erreur
$oracleHome = 'C:\oraclexe\app\oracle\product\11.2.0\server'
$env:ORACLE_HOME = $oracleHome
$env:PATH = "$oracleHome\bin;" + $env:PATH
$env:NLS_LANG = 'AMERICAN_AMERICA.AL32UTF8'
Remove-Item Env:TNS_ADMIN -ErrorAction SilentlyContinue

$commune = 'firestation/fire123@//100.84.12.30:1521/XE'
$locale  = 'firestation/fire123@//127.0.0.1:1522/XE'
$dossier = Join-Path $PSScriptRoot 'demo'
New-Item -ItemType Directory -Force $dossier | Out-Null
$dump = Join-Path $dossier 'firestation_commune.dmp'

function Test-Port($h, $p) {
    $c = New-Object Net.Sockets.TcpClient
    try { $r = $c.BeginConnect($h, $p, $null, $null); return ($r.AsyncWaitHandle.WaitOne(4000) -and $c.Connected) }
    finally { $c.Close() }
}
function Invoke-Sql($connexion, $sql) {
    $sql + "`nEXIT`n" | & "$oracleHome\bin\sqlplus.exe" -S -L $connexion
}

Write-Host "1/4 Verification des deux bases..."
if (-not (Test-Port '100.84.12.30' 1521)) { throw "Base commune injoignable (100.84.12.30:1521) : PC de Rayen eteint ou Tailscale coupe." }
if (-not (Test-Port '127.0.0.1' 1522))    { throw "Oracle XE local injoignable (127.0.0.1:1522) : demarrer OracleServiceXE et OracleXETNSListener." }
$nb = (Invoke-Sql $locale "SET HEADING OFF FEEDBACK OFF`nSELECT COUNT(*) FROM USER_TABLES;") -join '' -replace '\s', ''
if ($nb -notmatch '^\d+$') { throw "Connexion locale FIRESTATION impossible ($nb). Faire d'abord l'etape 1 (demo_locale_1_creer_utilisateur.sql)." }

if ([int]$nb -gt 0) {
    if (-not $Remplacer) { throw "Le schema LOCAL contient deja $nb table(s). Relancer avec -Remplacer pour le vider et recopier." }
    Write-Host "2/4 Vidage du schema LOCAL (127.0.0.1:1522 uniquement)..."
    Invoke-Sql $locale @"
BEGIN
  FOR o IN (SELECT object_name, object_type FROM user_objects
             WHERE object_type IN ('TABLE','VIEW','SEQUENCE','PROCEDURE','FUNCTION','PACKAGE','SYNONYM')) LOOP
    BEGIN
      IF o.object_type = 'TABLE' THEN
        EXECUTE IMMEDIATE 'DROP TABLE "' || o.object_name || '" CASCADE CONSTRAINTS PURGE';
      ELSE
        EXECUTE IMMEDIATE 'DROP ' || o.object_type || ' "' || o.object_name || '"';
      END IF;
    EXCEPTION WHEN OTHERS THEN NULL;
    END;
  END LOOP;
END;
/
"@ | Out-Null
} else { Write-Host "2/4 Schema local vide : rien a supprimer." }

Write-Host "3/4 Export de la base commune (lecture seule)..."
& "$oracleHome\bin\exp.exe" $commune "owner=firestation" "file=$dump" "log=$dossier\export.log" "statistics=none" 2>&1 | Out-Null
if (-not (Test-Path $dump)) { throw "Export echoue : voir $dossier\export.log" }

Write-Host "4/4 Import dans la base locale..."
& "$oracleHome\bin\imp.exe" $locale "fromuser=firestation" "touser=firestation" "file=$dump" "log=$dossier\import.log" "ignore=y" 2>&1 | Out-Null

$res = Invoke-Sql $locale "SET HEADING OFF FEEDBACK OFF`nSELECT COUNT(*) FROM USER_TABLES;`nSELECT COUNT(*) FROM INTERVENTION;"
Write-Host ("Termine. Tables locales / interventions : " + (($res | Where-Object { $_.Trim() }) -join ' / '))
Write-Host "Journaux : $dossier\export.log et $dossier\import.log"
