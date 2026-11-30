-- =====================================================================
--  Employés de démonstration (16) - Oracle 11g XE
--  A exécuter dans SQL Developer avec F5. Sans danger : n'ajoute rien si
--  la table EMPLOYES contient déjà des lignes. Les colonnes obligatoires de
--  la table de l'équipe (MOT_DE_PASSE, etc.) sont remplies automatiquement.
-- =====================================================================
SET SERVEROUTPUT ON;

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

SELECT COUNT(*) AS employes FROM EMPLOYES;
