-- =====================================================================
--  Base de DEMONSTRATION locale (soutenance AA4) - etape 1
--  A lancer UNE fois, connecte comme SYSTEM sur l'Oracle XE de TON PC :
--    Menu Demarrer > "Run SQL Command Line", puis :
--      CONNECT system@//127.0.0.1:1522/XE
--      (tape ton mot de passe SYSTEM)
--      @"C:\Users\barou\Downloads\FireStation_final_corrige (1)\FireStation\sql\demo_locale_1_creer_utilisateur.sql"
--  Cree l'utilisateur FIRESTATION (meme nom / mot de passe que l'application).
--  Ne touche PAS a la base commune du groupe.
-- =====================================================================
WHENEVER SQLERROR CONTINUE

CREATE USER firestation IDENTIFIED BY fire123
  DEFAULT TABLESPACE users
  TEMPORARY TABLESPACE temp
  QUOTA UNLIMITED ON users;

GRANT CONNECT, RESOURCE TO firestation;
GRANT CREATE VIEW, CREATE SEQUENCE, CREATE TRIGGER, CREATE PROCEDURE, CREATE SYNONYM TO firestation;

PROMPT Utilisateur FIRESTATION pret sur la base locale (127.0.0.1:1522/XE).
