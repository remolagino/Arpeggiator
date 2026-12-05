---
description: Architecture modulaire stricte — interdiction des fichiers fourre-tout
---

# Règles d'architecture et de structuration du code

1. **Modularité stricte par rôle et par scope :**
   - Toujours structurer le code en fichiers et modules séparés, chacun ayant une responsabilité unique, claire et bien délimitée (ex. transport, matériel/pilotes, logique métier/moteurs, UI/rendu, persistance, types partagés).
   - **Les énormes fichiers fourre-tout sont strictement interdits** (notamment ne jamais laisser `main.cpp` ou tout autre fichier d'entrée grossir en concentrant plusieurs responsabilités).
2. **Fonctions courtes et découpage propre :**
   - Chaque fonction doit avoir un rôle clair, un scope minimal et une taille raisonnable.
   - Dès qu'une nouvelle fonctionnalité ou un nouveau sous-système est ajouté, créer ou enrichir un module dédié plutôt que de tout empiler dans le fichier principal.
3. **Anticipation dès la conception :**
   - Appliquer ce découpage dès le début du développement (même en phase de prototype), sans attendre que le fichier devienne trop gros pour refactoriser.
