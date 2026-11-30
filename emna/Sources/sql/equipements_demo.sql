-- =====================================================================
--  Équipements de démonstration (23) - Oracle 11g XE
--  A exécuter dans SQL Developer avec F5 (Sortie SGBD activée).
--  Sans danger : n'ajoute rien si la table EQUIPEMENTS contient déjà des lignes.
--  Les véhicules cités (201 TU 4501 ... 208 TU 4508) viennent de ressources_demo.sql.
--
--  DIAGNOSTIC si le message affiché est « insertion ignoree » :
--    SELECT column_name, data_type, nullable FROM user_tab_columns
--    WHERE table_name = 'EQUIPEMENTS' ORDER BY column_id;
-- =====================================================================
SET SERVEROUTPUT ON;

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

SELECT COUNT(*) AS equipements FROM EQUIPEMENTS;
