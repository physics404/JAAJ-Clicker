<p align="center">
  <img src="assets/logo.png" alt="JAAJ Clicker" width="280">
</p>

<p align="center"><a href="README.md">English</a> · <b>Français</b></p>

# JAAJ Clicker

Un autoclicker pour Minecraft 1.8.9, fait pour le serveur **Pit Classic**, qui autorise les autoclickers et les correctifs du hit delay.

C'est un seul `.exe` pour Windows. Il n'y a rien à installer et aucun mod à ajouter à ton launcher.

## Fonctions

- **Clic gauche et clic droit**, chacun avec sa plage de CPS. Les valeurs peuvent avoir une décimale, par exemple 20,5.
- **Spikes** (clic gauche) : de courtes rafales de clics plus rapides. Clique sur Spikes pour ouvrir sa page, puis choisis un style (Léger, Combo, Agressif) ou ouvre Réglages fins : la vitesse (quelques CPS au-dessus de ton max, ou un CPS exact), la durée, la montée, la fréquence et la pause entre deux rafales. Un aperçu simule un combat avec tes réglages.
- **Déclencheurs des spikes** : choisis ce qui lance une rafale :
  - **Aléatoire**, éventuellement seulement quand tu vises un joueur ;
  - **Ouverture**, dès que tu vises un joueur ;
  - **Hit reset**, pile quand le joueur que tu as touché peut reprendre des dégâts ;
  - **Riposte**, juste après avoir pris un coup.
- **Aucun trou** : les clics ne descendent jamais sous ton CPS min, tu ne laisses jamais d'ouverture.
- **No Hit Delay** : supprime le délai de la 1.8 après un coup raté. Toujours actif, il n'y a rien à régler.
- **Jitter**, **Inventaire** et **Casser les blocs** (sous Plus, dans la carte du clic gauche) :
  - **Jitter** : petits mouvements de visée aléatoires pendant les clics ;
  - **Inventaire** : continue le clic gauche dans les inventaires et les coffres, avec son propre CPS, mais jamais dans le chat ni le menu pause ;
  - **Casser les blocs** : maintient le clic au lieu de spammer quand tu vises un bloc.
- **Objets** : choisis des objets pour qu'un clic ne marche que quand tu les as en main. Gauche : épées, haches ou main vide. Droite : blocs, canne à pêche ou projectiles. Rien de choisi : tous les objets marchent.
- **Canne** : choisis l'objet Canne sur le clic droit pour donner à la canne à pêche son propre CPS, plus lent.
- **Objets protégés** : le clic droit ne spamme jamais les arcs, la nourriture, les potions, les seaux ni les ender pearls.
- **Profils** : enregistre tes réglages sous un nom, puis passe de l'un à l'autre depuis le menu en haut ou avec une touche.
- **Partage de profils** : le bouton Partager donne un code à envoyer à un ami. Il le colle dans Importer, dans l'onglet Paramètres.
- **CPS en direct** : chaque carte affiche les clics vraiment envoyés pendant la dernière seconde.
- **Arène** : maintiens un bouton de la souris sur le test de clic pour voir tes clics en graphique, sans Minecraft. Un joueur simulé encaisse tes coups : les rafales sont en orange, les coups en vert. À côté, les Stats de combat montrent tes vrais combats dans Minecraft : coups, précision, temps entre deux coups, meilleur combo et ta latence, mesurée sur tes premiers coups.
- **Touches** : une touche par colonne l'active ou la coupe, et une touche passe au profil suivant. Règle-les dans l'onglet Paramètres. Une touche ne peut servir qu'à une chose.
- **Français ou anglais** : choisis la langue dans l'onglet Paramètres.
- **Connexion au jeu** : la barre du haut montre si le clicker est connecté au jeu. Clique dessus pour savoir quoi faire quand il ne l'est pas.

## Utilisation

1. Lance Minecraft 1.8.9.
2. Lance `JAAJ Clicker.exe`.
3. Maintiens le bouton gauche ou droit de la souris en jeu. Le clicker clique tant que le bouton est maintenu.

Pour taper une valeur exacte, clique sur le nombre à côté d'un slider (ou double-clique sur le slider), tape-la, puis appuie sur Entrée.

Les réglages sont enregistrés tout seuls dans `config.ini`, à côté de l'exe. Quand un profil est choisi, chaque changement va dans ce profil.

## Compiler

Il faut Visual Studio 2022 Build Tools avec la charge de travail C++.

```powershell
$cmake = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
& $cmake -S . -B build -G "Visual Studio 17 2022" -A x64
& $cmake --build build --config Release
```

Le programme est créé dans `build/Release/JAAJ Clicker.exe`.

## Bon à savoir

- No Hit Delay, Inventaire, Objets, Casser les blocs, les déclencheurs des spikes et les Stats de combat ont besoin d'une petite DLL chargée dans le jeu. Le clicker la charge tout seul. Ton antivirus peut afficher un avertissement.
- Après une mise à jour du clicker, relance Minecraft pour que le jeu charge la nouvelle DLL.
- Compatible : Minecraft 1.8.9 vanilla, OptiFine et Forge, avec Java 64 bits. Les clients comme Lunar ou Badlion ne sont pas compatibles.
- Utilise-le seulement sur les serveurs qui autorisent les autoclickers.

## Licence

© wheezaa. Tous droits réservés.

Le code et les logos (`assets/`, sauf `assets/fonts/`) sont l'œuvre originale de l'auteur. Ils ne peuvent pas être copiés, modifiés ni partagés sans autorisation.

Le code tiers dans `external/` garde sa propre licence :

- [Dear ImGui](https://github.com/ocornut/imgui) : MIT
- [stb_image](https://github.com/nothings/stb) : MIT ou domaine public
- En-têtes JNI d'OpenJDK 8 : GPLv2 avec l'exception Classpath

La police [Nunito](https://github.com/googlefonts/nunito) dans `assets/fonts/` est sous SIL Open Font License 1.1 (`assets/fonts/OFL.txt`).
