# Historique Git

Commandes utilisées pour cette intégration.

```powershell
git status --short --branch
git remote -v
git branch --all
git log -1 --oneline
git check-ref-format --branch integration-avec-arduino
git switch -c integration-avec-arduino
git status --short -- FireStation
git add -- FireStation
git diff --cached --stat
git commit -m "Integrer FireStation et le module Arduino"
git push -u origin integration-avec-arduino
```

Les fichiers de compilation et les préférences locales de Qt Creator de l'archive ont été exclus.

## Nettoyage de la branche

```powershell
git rm -r --cached -- . ':(exclude)FireStation'
git add -- FireStation/HISTORIQUE_GIT.md
git commit -m "Conserver uniquement FireStation"
git push origin integration-avec-arduino
```
