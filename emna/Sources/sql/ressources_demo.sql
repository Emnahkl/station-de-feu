-- =====================================================================
--  Ressources de démonstration pour l'AFFECTATION AUTOMATIQUE
--  (employés, véhicules, équipements) - Oracle 11g XE
--
--  A exécuter dans SQL Developer avec F5 (« Exécuter le script »).
--  Le script est SANS DANGER :
--    * une table n'est créée que si elle n'existe pas encore ;
--    * des lignes ne sont ajoutées que si la table est VIDE ;
--    * si la table de l'équipe a d'autres colonnes obligatoires, l'insertion
--      est ignorée et un message s'affiche (ajoutez alors les données avec
--      les pages Employés / Véhicules / Équipements).
--  Pensez à activer : Affichage > Sortie SGBD (pour voir les messages).
-- =====================================================================
SET SERVEROUTPUT ON;

-- ---------------------------------------------------------------------
-- 1) Création des tables si elles n'existent pas
-- ---------------------------------------------------------------------
DECLARE
  n NUMBER;
BEGIN
  SELECT COUNT(*) INTO n FROM user_tables WHERE table_name = 'EMPLOYES';
  IF n = 0 THEN
    EXECUTE IMMEDIATE 'CREATE TABLE EMPLOYES (
      ID_EMPLOYE  NUMBER PRIMARY KEY,
      NOM_PRENOM  VARCHAR2(80) NOT NULL,
      GRADE       VARCHAR2(40),
      SPECIALITE  VARCHAR2(60))';
  END IF;

  SELECT COUNT(*) INTO n FROM user_tables WHERE table_name = 'VEHICULES';
  IF n = 0 THEN
    EXECUTE IMMEDIATE 'CREATE TABLE VEHICULES (
      IMMATRICULATION VARCHAR2(20) PRIMARY KEY,
      TYPE            VARCHAR2(60),
      MODELE          VARCHAR2(60),
      ETAT            VARCHAR2(30),
      KILOMETRAGE     NUMBER DEFAULT 0)';
  END IF;

  SELECT COUNT(*) INTO n FROM user_tables WHERE table_name = 'EQUIPEMENTS';
  IF n = 0 THEN
    EXECUTE IMMEDIATE 'CREATE TABLE EQUIPEMENTS (
      ID_EQUIPEMENT   NUMBER PRIMARY KEY,
      CATEGORIE       VARCHAR2(60) NOT NULL,
      QUANTITE        NUMBER DEFAULT 1,
      ETAT            VARCHAR2(30),
      DATE_PEREMPTION DATE,
      IMMATRICULATION VARCHAR2(20))';
  END IF;

  SELECT COUNT(*) INTO n FROM user_tables WHERE table_name = 'PARTICIPER_UTILISER';
  IF n = 0 THEN
    EXECUTE IMMEDIATE 'CREATE TABLE PARTICIPER_UTILISER (
      ID_EMPLOYE      NUMBER       NOT NULL,
      IMMATRICULATION VARCHAR2(20) NOT NULL,
      ID_INTERVENTION NUMBER       NOT NULL,
      CONSTRAINT PK_PARTICIPER PRIMARY KEY (ID_EMPLOYE, IMMATRICULATION, ID_INTERVENTION))';
  END IF;

  SELECT COUNT(*) INTO n FROM user_tables WHERE table_name = 'NECESSITER';
  IF n = 0 THEN
    EXECUTE IMMEDIATE 'CREATE TABLE NECESSITER (
      ID_EQUIPEMENT   NUMBER NOT NULL,
      ID_INTERVENTION NUMBER NOT NULL,
      CONSTRAINT PK_NECESSITER PRIMARY KEY (ID_EQUIPEMENT, ID_INTERVENTION))';
  END IF;
EXCEPTION WHEN OTHERS THEN
  DBMS_OUTPUT.PUT_LINE('Creation des tables : ' || SQLERRM);
END;
/

-- ---------------------------------------------------------------------
-- 2) Employés (16) : grades et spécialités variés
--    (les colonnes obligatoires de la table de l'équipe, comme MOT_DE_PASSE, sont remplies automatiquement)
-- ---------------------------------------------------------------------
DECLARE
  TYPE t_liste IS TABLE OF VARCHAR2(200);
  emp t_liste := t_liste(
      '1|Ben Salah Karim|Capitaine|Incendie',
      '2|Trabelsi Sami|Lieutenant|Incendie',
      '3|Gharbi Mehdi|Adjudant|Sauvetage',
      '4|Jlassi Nour|Sergent|Secours à personne',
      '5|Mansouri Rania|Sergent|Ambulancier',
      '6|Hamdi Youssef|Caporal|Désincarcération routier',
      '7|Chebbi Amine|Sapeur|Incendie',
      '8|Dridi Sana|Sapeur|Secours à personne',
      '9|Bouaziz Walid|Caporal|Risques technologiques (gaz)',
      '10|Karray Ines|Lieutenant|Secours à personne',
      '11|Maaloul Firas|Sapeur|Sauvetage nautique',
      '12|Ayari Hatem|Commandant|Incendie',
      '13|Saidi Mariem|Agent|Secours à personne',
      '14|Zouari Bilel|Sergent|Risques technologiques (gaz)',
      '15|Ferchichi Salma|Sapeur|Sauvetage',
      '16|Jebali Anis|Caporal|Incendie'
  );
  n          NUMBER;
  extra_cols VARCHAR2(1000);
  extra_vals VARCHAR2(1000);
  v_val      VARCHAR2(200);
BEGIN
  SELECT COUNT(*) INTO n FROM EMPLOYES;
  IF n > 0 THEN
    DBMS_OUTPUT.PUT_LINE('EMPLOYES : deja remplie (' || n || ' lignes), rien ajoute.');
    RETURN;
  END IF;
  FOR i IN 1 .. emp.COUNT LOOP
    extra_cols := NULL;
    extra_vals := NULL;
    -- colonnes OBLIGATOIRES de la table de l'équipe (ex. MOT_DE_PASSE) : remplies automatiquement
    FOR c IN (SELECT column_name, data_type, data_length
              FROM user_tab_columns
              WHERE table_name = 'EMPLOYES' AND nullable = 'N'
                AND column_name NOT IN ('ID_EMPLOYE', 'NOM_PRENOM', 'GRADE', 'SPECIALITE')
              ORDER BY column_id) LOOP
      extra_cols := extra_cols || ', ' || c.column_name;
      IF c.data_type IN ('VARCHAR2', 'CHAR', 'NVARCHAR2', 'NCHAR') THEN
        IF c.column_name LIKE '%MAIL%' THEN
          v_val := 'demo' || i || '@safestation.tn';
        ELSIF c.column_name LIKE '%PASS%' THEN
          v_val := 'demo1234';
        ELSE
          v_val := 'demo' || i;
        END IF;
        extra_vals := extra_vals || ', ''' || SUBSTR(v_val, 1, c.data_length) || '''';
      ELSIF c.data_type = 'NUMBER' THEN
        extra_vals := extra_vals || ', ' || i;
      ELSIF c.data_type = 'DATE' THEN
        extra_vals := extra_vals || ', SYSDATE';
      ELSIF c.data_type LIKE 'TIMESTAMP%' THEN
        extra_vals := extra_vals || ', SYSTIMESTAMP';
      ELSE
        extra_vals := extra_vals || ', NULL';
      END IF;
    END LOOP;
    EXECUTE IMMEDIATE 'INSERT INTO EMPLOYES (ID_EMPLOYE, NOM_PRENOM, GRADE, SPECIALITE' || extra_cols || ') VALUES ('
      || REGEXP_SUBSTR(emp(i), '[^|]+', 1, 1) || ', '''
      || REGEXP_SUBSTR(emp(i), '[^|]+', 1, 2) || ''', '''
      || REGEXP_SUBSTR(emp(i), '[^|]+', 1, 3) || ''', '''
      || REGEXP_SUBSTR(emp(i), '[^|]+', 1, 4) || '''' || extra_vals || ')';
  END LOOP;
  COMMIT;
  DBMS_OUTPUT.PUT_LINE('EMPLOYES : ' || emp.COUNT || ' lignes ajoutees.');
EXCEPTION WHEN OTHERS THEN
  ROLLBACK;
  DBMS_OUTPUT.PUT_LINE('EMPLOYES (insertion ignoree) : ' || SQLERRM);
END;
/

-- ---------------------------------------------------------------------
-- 3) Véhicules (10) : dont un en maintenance et un en panne (non proposés)
-- ---------------------------------------------------------------------
DECLARE
  n NUMBER;
BEGIN
  SELECT COUNT(*) INTO n FROM VEHICULES;
  IF n = 0 THEN
    INSERT INTO VEHICULES (IMMATRICULATION, TYPE, MODELE, ETAT, KILOMETRAGE) VALUES ('201 TU 4501', 'Camion incendie FPT',        'Renault Midlum',   'Bon état',        28000);
    INSERT INTO VEHICULES (IMMATRICULATION, TYPE, MODELE, ETAT, KILOMETRAGE) VALUES ('202 TU 4502', 'Camion-citerne',            'Mercedes Atego',   'Bon état',        41000);
    INSERT INTO VEHICULES (IMMATRICULATION, TYPE, MODELE, ETAT, KILOMETRAGE) VALUES ('203 TU 4503', 'Échelle pivotante',         'Iveco Magirus',    'Bon état',        19000);
    INSERT INTO VEHICULES (IMMATRICULATION, TYPE, MODELE, ETAT, KILOMETRAGE) VALUES ('204 TU 4504', 'Ambulance VSAV',            'Renault Master',   'Bon état',        52000);
    INSERT INTO VEHICULES (IMMATRICULATION, TYPE, MODELE, ETAT, KILOMETRAGE) VALUES ('205 TU 4505', 'Ambulance VSAV',            'Mercedes Sprinter','Bon état',        33000);
    INSERT INTO VEHICULES (IMMATRICULATION, TYPE, MODELE, ETAT, KILOMETRAGE) VALUES ('206 TU 4506', 'Secours routier VSR',       'Iveco Daily',      'Bon état',        24000);
    INSERT INTO VEHICULES (IMMATRICULATION, TYPE, MODELE, ETAT, KILOMETRAGE) VALUES ('207 TU 4507', 'Véhicule d''intervention technique', 'Toyota Hilux', 'Bon état', 15000);
    INSERT INTO VEHICULES (IMMATRICULATION, TYPE, MODELE, ETAT, KILOMETRAGE) VALUES ('208 TU 4508', 'Pompe tout terrain',        'Land Rover Defender','Bon état',      37000);
    INSERT INTO VEHICULES (IMMATRICULATION, TYPE, MODELE, ETAT, KILOMETRAGE) VALUES ('209 TU 4509', 'Ambulance',                 'Renault Trafic',   'En maintenance',  61000);
    INSERT INTO VEHICULES (IMMATRICULATION, TYPE, MODELE, ETAT, KILOMETRAGE) VALUES ('210 TU 4510', 'Camion incendie',           'Renault Kerax',    'En panne',        88000);
    COMMIT;
    DBMS_OUTPUT.PUT_LINE('VEHICULES : 10 lignes ajoutees.');
  ELSE
    DBMS_OUTPUT.PUT_LINE('VEHICULES : deja remplie (' || n || ' lignes), rien ajoute.');
  END IF;
EXCEPTION WHEN OTHERS THEN
  ROLLBACK;
  DBMS_OUTPUT.PUT_LINE('VEHICULES (insertion ignoree) : ' || SQLERRM);
END;
/

-- ---------------------------------------------------------------------
-- 4) Équipements (23) : dans un véhicule (IMMATRICULATION) ou au dépôt (NULL), dont un périmé et un hors service
--    (les colonnes obligatoires de la table de l'équipe sont remplies automatiquement)
-- ---------------------------------------------------------------------
DECLARE
  TYPE t_liste IS TABLE OF VARCHAR2(300);
  eq t_liste := t_liste(
      '1|Extincteur à poudre|6|Bon état|400|201 TU 4501',
      '2|Lance incendie|4|Bon état|-|201 TU 4501',
      '3|Tuyau incendie|8|Bon état|-|202 TU 4502',
      '4|Appareil respiratoire|6|Bon état|300|-',
      '5|Casque de protection|12|Bon état|-|-',
      '6|Échelle portative|3|Bon état|-|203 TU 4503',
      '7|Hache de sapeur|4|Bon état|-|-',
      '8|Matériel de désincarcération|2|Bon état|-|206 TU 4506',
      '9|Civière|4|Bon état|-|204 TU 4504',
      '10|Brancard|3|Bon état|-|205 TU 4505',
      '11|Trousse de secours|8|Bon état|200|204 TU 4504',
      '12|Défibrillateur|3|Bon état|500|205 TU 4505',
      '13|Bouteille oxygène|5|Bon état|250|204 TU 4504',
      '14|Collier cervical|6|Bon état|-|206 TU 4506',
      '15|Cône de signalisation|10|Bon état|-|206 TU 4506',
      '16|Détecteur de gaz|3|Bon état|-|207 TU 4507',
      '17|Masque de protection|6|Bon état|350|207 TU 4507',
      '18|Combinaison anti-feu|5|Bon état|-|-',
      '19|Motopompe|2|Bon état|-|208 TU 4508',
      '20|Gilet de sauvetage|8|Bon état|-|-',
      '21|Corde de sauvetage|4|Bon état|-|-',
      '22|Trousse de secours (ancienne)|2|Bon état|-30|-',
      '23|Bateau pneumatique|1|Hors service|-|-'
  );
  n          NUMBER;
  extra_cols VARCHAR2(1000);
  extra_vals VARCHAR2(1000);
  v_val      VARCHAR2(200);
  f_perem    VARCHAR2(30);
  f_immat    VARCHAR2(40);
BEGIN
  SELECT COUNT(*) INTO n FROM EQUIPEMENTS;
  IF n > 0 THEN
    DBMS_OUTPUT.PUT_LINE('EQUIPEMENTS : deja remplie (' || n || ' lignes), rien ajoute.');
    RETURN;
  END IF;
  FOR i IN 1 .. eq.COUNT LOOP
    extra_cols := NULL;
    extra_vals := NULL;
    -- colonnes OBLIGATOIRES supplémentaires de la table de l'équipe : remplies automatiquement
    FOR c IN (SELECT column_name, data_type, data_length
              FROM user_tab_columns
              WHERE table_name = 'EQUIPEMENTS' AND nullable = 'N'
                AND column_name NOT IN ('ID_EQUIPEMENT', 'CATEGORIE', 'QUANTITE', 'ETAT',
                                        'DATE_PEREMPTION', 'IMMATRICULATION')
              ORDER BY column_id) LOOP
      extra_cols := extra_cols || ', ' || c.column_name;
      IF c.data_type IN ('VARCHAR2', 'CHAR', 'NVARCHAR2', 'NCHAR') THEN
        v_val := 'demo' || i;
        extra_vals := extra_vals || ', ''' || SUBSTR(v_val, 1, c.data_length) || '''';
      ELSIF c.data_type = 'NUMBER' THEN
        extra_vals := extra_vals || ', ' || i;
      ELSIF c.data_type = 'DATE' THEN
        extra_vals := extra_vals || ', SYSDATE';
      ELSIF c.data_type LIKE 'TIMESTAMP%' THEN
        extra_vals := extra_vals || ', SYSTIMESTAMP';
      ELSE
        extra_vals := extra_vals || ', NULL';
      END IF;
    END LOOP;
    f_perem := REGEXP_SUBSTR(eq(i), '[^|]+', 1, 5);
    f_immat := REGEXP_SUBSTR(eq(i), '[^|]+', 1, 6);
    EXECUTE IMMEDIATE 'INSERT INTO EQUIPEMENTS (ID_EQUIPEMENT, CATEGORIE, QUANTITE, ETAT, DATE_PEREMPTION, IMMATRICULATION'
      || extra_cols || ') VALUES ('
      || REGEXP_SUBSTR(eq(i), '[^|]+', 1, 1) || ', '''
      || REGEXP_SUBSTR(eq(i), '[^|]+', 1, 2) || ''', '
      || REGEXP_SUBSTR(eq(i), '[^|]+', 1, 3) || ', '''
      || REGEXP_SUBSTR(eq(i), '[^|]+', 1, 4) || ''', '
      || CASE WHEN f_perem = '-' THEN 'NULL' ELSE 'SYSDATE + (' || f_perem || ')' END || ', '
      || CASE WHEN f_immat = '-' THEN 'NULL' ELSE '''' || f_immat || '''' END
      || extra_vals || ')';
  END LOOP;
  COMMIT;
  DBMS_OUTPUT.PUT_LINE('EQUIPEMENTS : ' || eq.COUNT || ' lignes ajoutees.');
EXCEPTION WHEN OTHERS THEN
  ROLLBACK;
  DBMS_OUTPUT.PUT_LINE('EQUIPEMENTS (insertion ignoree) : ' || SQLERRM);
END;
/

-- ---------------------------------------------------------------------
-- 5) Vérification : doit afficher 16 / 10 / 23 (ou plus si l'équipe a déjà des données)
-- ---------------------------------------------------------------------
SELECT (SELECT COUNT(*) FROM EMPLOYES)    AS employes,
       (SELECT COUNT(*) FROM VEHICULES)   AS vehicules,
       (SELECT COUNT(*) FROM EQUIPEMENTS) AS equipements
FROM DUAL;
