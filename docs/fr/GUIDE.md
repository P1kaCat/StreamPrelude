# Guide utilisateur (français)

## Installation (Windows)

Lancez l'installateur `streamprelude-0.1.0-windows-x64-installer.exe`, ou
extrayez le ZIP dans `C:\ProgramData\obs-studio\plugins\`. Redémarrez OBS
(version 31 ou plus récente), puis ouvrez **Docks → StreamPrelude**.

## Mise en place d'une intro de 5 minutes

1. Ajoutez une source **Introduction de live** à votre scène « Starting soon ».
2. Onglet *Intro* : durée `00:05:00`, vidéo `intro.mp4`, scène de destination
   `Gameplay`.
3. Onglet *Overtime* : *Vidéo en boucle* → `overtime.mp4` (30 s). Choisissez ce
   qui s'affiche à zéro : texte personnalisé (« Le live commence bientôt... »),
   temps supplémentaire (`+00:42`), animation d'attente, 00:00 ou rien.
4. Cliquez sur **Lancer l'intro**. À 00:00, l'overtime démarre seul et tourne en
   boucle jusqu'à ce que vous cliquiez sur **Passer au live**.

Les réglages sont enregistrés automatiquement. Pendant une intro, les
modifications sont appliquées à la fin de celle-ci, sans la perturber.

## Boutons

Lancer l'intro · Pause · Reprendre · Réinitialiser · Passer à l'overtime ·
Passer au live · Arrêter · Aperçu (projecteur fenêtré). Chaque bouton n'est actif
que lorsque l'action est possible.

## Durées différentes vidéo / décompte

Lire une fois puis arrêter · Répéter la vidéo · Figer la dernière image ·
Ajuster le décompte à la vidéo · Adapter la vitesse (uniquement si vous le
choisissez). Vos fichiers ne sont jamais modifiés.

## Décompte

Formats MM:SS, HH:MM:SS, « 4 min 05 s », secondes. Police, taille, gras,
italique, couleur, opacité, contour, ombre, dégradé, alignement, position,
marges, échelle ; animations (fondu, pulsation, rebond à chaque seconde,
changement de couleur à la fin). La source **Décompte de l'introduction**
permet de placer le décompte librement dans n'importe quelle scène.

## Audio

Son des vidéos, musique externe, les deux, ou silence. Volumes séparés, muet,
fondu d'entrée, fondu de sortie au passage au live, fondu enchaîné à puissance
constante entre intro et overtime. La musique externe continue sans redémarrer.
Comme une scène imbriquée, la source n'a pas d'entrée propre dans le mixeur
audio d'OBS : son son sort par la scène qui la contient. Réglez volumes, fondus,
fondu enchaîné intro → overtime, monitoring et coupure immédiate au passage au
live dans l'onglet Audio du dock ; les pistes audio 1 à 6 se choisissent dans
les propriétés de la source. Le dock affiche le niveau audio réellement reçu de
chaque couche, ou « aucune piste audio » si un fichier n'en a pas.

## Automatisation

Démarrage au lancement du streaming, à l'activation d'une scène, à l'activation
de la source ; raccourcis clavier (*Paramètres → Raccourcis → StreamPrelude*) ;
commande distante par obs-websocket (Stream Deck, Touch Portal) — voir
[REMOTE_API.md](../REMOTE_API.md). En mode Studio, sélectionner une scène dans
l'aperçu ne déclenche jamais l'intro.

## Erreurs

Les erreurs sont affichées clairement dans le dock (fichier introuvable, vidéo
illisible, scène de destination supprimée…). Si la scène de destination est
introuvable, l'overtime continue. StreamPrelude n'arrête jamais votre diffusion.
