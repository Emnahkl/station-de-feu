-- =====================================================================
--  Renforts externes (protection civile, caserne voisine...) demandes pour une intervention
--  A executer dans SQL Developer (F5), APRES sql/interventions.sql. Relancable sans danger.
--  Une seule demande a la fois par intervention ; supprimee avec l'intervention (ON DELETE CASCADE).
-- =====================================================================
DECLARE
  n NUMBER;
BEGIN
  SELECT COUNT(*) INTO n FROM USER_TABLES WHERE TABLE_NAME = 'RENFORT';
  IF n = 0 THEN
    EXECUTE IMMEDIATE 'CREATE TABLE RENFORT (
      ID_RENFORT      NUMBER PRIMARY KEY,
      ID_INTERVENTION NUMBER NOT NULL,
      ORGANISME       VARCHAR2(60) NOT NULL,
      DETAIL          VARCHAR2(300),
      DATE_DEMANDE    DATE DEFAULT SYSDATE,
      CONSTRAINT UQ_RENFORT_INTERV UNIQUE (ID_INTERVENTION),
      CONSTRAINT FK_RENFORT_INTERV FOREIGN KEY (ID_INTERVENTION)
        REFERENCES INTERVENTIONS (ID_INTERVENTION) ON DELETE CASCADE)';
  END IF;
  SELECT COUNT(*) INTO n FROM USER_SEQUENCES WHERE SEQUENCE_NAME = 'SEQ_RENFORT';
  IF n = 0 THEN
    EXECUTE IMMEDIATE 'CREATE SEQUENCE SEQ_RENFORT START WITH 1 INCREMENT BY 1 NOCACHE';
  END IF;
END;
/
