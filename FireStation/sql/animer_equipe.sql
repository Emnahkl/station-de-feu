-- Base de l'equipe (firestation_equipe) : table d'association ANIMER
-- (animateurs des campagnes). Les autres tables (SENSIBILISATION, EMPLOYE,
-- ZONE_COUVERTURE, INTERVENTION) existent deja dans la base de l'equipe.
-- Deja executee le 29/11/2026 ; a relancer seulement sur une nouvelle base.
CREATE TABLE ANIMER (
    id_employe  NUMBER NOT NULL,
    id_campagne NUMBER NOT NULL,
    CONSTRAINT pk_animer PRIMARY KEY (id_employe, id_campagne),
    CONSTRAINT fk_animer_employe FOREIGN KEY (id_employe) REFERENCES EMPLOYE (id_employe) ON DELETE CASCADE,
    CONSTRAINT fk_animer_sensi FOREIGN KEY (id_campagne) REFERENCES SENSIBILISATION (id_campagne) ON DELETE CASCADE
);
