# RACK beta 4.2, mode d'emploi

Une groovebox à quatre pistes. Chaque piste est ce que tu veux : batterie, basse, accords, lead, pads ou cordes. Au premier démarrage le projet est vide.

À l'allumage, le logo RACK s'affiche un peu plus d'une seconde. Un bouton ou une touche passe directement à l'accueil.

## Les trois boutons rotatifs du haut
- **SELECT** : la piste, dans toutes les vues.
- **PRESET** : les pages de la vue où tu es. Sur l'accueil : Level, Echo, Reverb, Side. Dans le rack : SOUND, FILTER, ENV, FX, SIDE, MIX, ARP. Dans SEQ : le clip. Dans GLO : ses quatre pages.
- **ALGO** : ce qui est écrit entre les deux flèches, par exemple le son, le type de filtre, l'effet affiché, la source du sidechain ou l'accord.

**EDIT** passe des quatre pistes au rack de la piste choisie, et retour.

**K1 à K4** tournent les réglages affichés. Les petits carrés en haut à droite disent combien de pages a la partie, et laquelle est affichée.

## L'accueil (HOME)
- Les quatre pistes, leurs quatre clips et leur niveau. Une barre blanche avance dans chaque clip qui joue.
- En bas de chaque piste, deux icônes. Le **rond rouge** : c'est la piste choisie, celle que le clavier joue et que REC enregistre. Le **haut-parleur** : la piste s'entend. Barré sur fond jaune, elle est coupée. Un **S** sur fond bleu : elle est en solo.
- **SEL** : couper la piste, puis solo, puis tout revient. **SEL maintenu + touche 1 à 4** : la même chose sur une piste au choix.
- **ALGO** : la ligne de clips suivante sur toutes les pistes. **HOME maintenu + touche blanche** : un seul clip.
- **OCT- / OCT+** : l'octave du clavier.

## Le type d'une piste (SOUND)
- La première page de SOUND : **K1 Type**, **K2 Sound**, **K3 Octave**, **K4 Level**. ALGO change aussi le son.
- Les types : Drums, Bass, Chords, Lead, Pads, Strings. Chacun propose ses sons, plus cinq sons de départ. Deux pistes peuvent avoir le même type, même deux batteries.
- Changer de type garde les clips. Le son, ses effets et ses LFO sont remplacés par ceux du nouveau son.
- Les pages suivantes sont les réglages de l'instrument.

## Les cordes (Strings)
Un nouvel instrument, avec dix sons.
- **Played by** : **Section** (plusieurs musiciens), **Solo** (un seul, son vibrato arrive après l'attaque) ou **Machine** (les string machines des années 70).
- **Bow** : le bruit et l'accroche de l'archet. **Bright** : la brillance. **Vibrato**.
- Page suivante : **Width** (largeur), **Body** (la caisse), **Octave** (une octave au-dessus), **Tune**.

## Enregistrer
- **REC**, puis **PLAY** ou une note : l'enregistrement part. **REC** encore : on garde et ça boucle.
- Règle d'abord la longueur dans **SEQ** avec **K4** : 1/4, 1/2, 1, 2 ou 4 mesures. On peut enregistrer depuis l'accueil ou depuis SEQ.
- Un clip garde jusqu'à 192 notes, contre 96 avant.
- Un clic donne le tempo quand la batterie est vide ou coupée. On peut l'enlever dans GLO, KEY, K3.
- **Effacer une séquence** : choisis son clip, puis garde **REC** appuyé une seconde. Une deuxième fois : le remettre.

## SEQ, le séquenceur
**PRESET** choisit le clip, **ALGO** la mesure affichée. Si tu allonges un clip, ce qu'il joue déjà est recopié dans la place ajoutée.

- **Batterie** : les 16 touches blanches sont les 16 pas, les touches noires ou K1 choisissent le son. Touche un pas, puis **K2** met un **roll** dessus : x2, x3, x4, x6 ou x8. **K3** : la force.
- **Les autres pistes** : une touche pose la note jouée. **K2** choisit la longueur (1/16T, 1/16, 1/8T, 1/8, 1/4T, 1/4, 1/2T, 1/2, 1, 2 ou 4 mesures), **K1** le départ, **K3** la force. Plusieurs touches au même endroit font un accord. Le clavier dessiné à gauche montre les notes, et celles qui sonnent s'allument.
  - Le départ avance de la longueur choisie : avec 1/4, il avance de 1/4 à chaque cran.
  - Pour partir d'ailleurs, par exemple 1.1.4 avec une longueur de 1/2 : garde **SEQ** appuyé et tourne **K1**, il avance alors de 1/16. Tu peux aussi le placer avec une longueur de 1/16, puis changer la longueur : le départ ne bouge pas.
  - La même touche au même endroit enlève la note. Si la longueur choisie a changé, elle donne d'abord cette longueur à la note.
  - Garder une touche appuyée et tourner **K2** change la longueur de cette note.
- **Ternaire** : le **T** veut dire triolet. Chaque clip retient s'il est en ternaire, et ce que tu enregistres dedans se cale alors sur les triolets.
  - Les autres pistes : choisis une longueur en T avec **K2**.
  - Batterie : **K2** s'appelle **Grid** tant qu'aucun pas n'est choisi. En 1/8T, il y a 12 pas par mesure, sur les 12 premières touches blanches. Si un pas est déjà choisi, garde **SEQ** appuyé et tourne **K2**. Pour des triolets deux fois plus rapides, mets un roll x2 sur les pas.
  - Changer de grille ne déplace pas ce qui est déjà posé : tu peux mélanger les deux dans un clip.
- **EDIT maintenu une seconde** : copier le clip dans le prochain clip vide.

## L'enveloppe (ENV)
L'ADSR est dessiné comme dans SYNTHLAB, sur toute la largeur. K1 à K4 règlent A, D, S et R. ALGO ne sert pas ici.

## Les effets (FX)
- Dix effets sur chaque piste, dans l'ordre affiché. Ceux qui sont en couleur sont allumés.
- **ALGO** : passer de l'un à l'autre. **FX** : allumer ou éteindre celui qui est affiché. **FX maintenu + touche blanche 1 à 10** : en allumer ou en éteindre un directement.
- Chaque effet garde ses réglages quand il est éteint.
- **EQ** : trois bandes, une page chacune (**PRESET**). **K1 Shape** choisit la forme : Off, Low cut, Low shelf, Bell, Notch, High shelf ou High cut. **K2** la fréquence, **K3** le gain, **K4** le Q. La courbe dessinée est la vraie réponse des trois bandes ensemble ; elle est grise quand l'EQ est éteint. Derrière, en couleur, le spectre en direct de la piste à la sortie de l'EQ. L'échelle est logarithmique, de 20 Hz à 20 kHz, avec les repères 100, 1K et 10K.
- Beat Repeat est le seul à ne pouvoir servir que sur une piste à la fois : l'allumer ailleurs le déplace.
- Si l'écran affiche « Too much: turn an effect off », le processeur est au maximum. **GLO** affiche sa charge en haut à droite. Au-dessus de 86 %, RACK allège les sons puis joue moins de notes à la fois, et remet tout quand la charge redescend.

## Le sidechain (SIDE)
Une piste source fait baisser la piste où tu es, par exemple le kick qui creuse la basse.
- **ALGO** : la source, au choix Kick ou une des autres pistes. **K1 Amount** : de combien la piste baisse. À 0 %, le sidechain est éteint.
- **K2 Thresh** : le seuil. La source agit quand elle le dépasse. **K3 Attack** et **K4 Release** : le temps pour baisser et pour remonter.
- À l'écran, sur deux secondes : la source en couleur, le seuil en pointillés, et en blanc le volume laissé à ta piste.
- Une source coupée avec SEL agit toujours : pratique pour un kick qu'on n'entend pas.

## Les LFO
- Tourne un réglage, puis appuie sur **LFO**. **K3** : la profondeur. **K2** : la vitesse. **ALGO** : la forme.
- Plus rapide : **LFO maintenu + tourner un bouton**. 16 LFO par projet.

## Le reste
- **GLO** : tempo, swing, volume, colle ; puis tonalité, gamme, clic et look ; puis l'echo et la reverb communs. Sa première page, Master, montre tout ce qui joue.
- **SAVE maintenu + touche blanche 1 à 8** : garder le projet. **SAVE**, puis une touche : en ouvrir un, ou en commencer un nouveau si la place est vide. Si le projet en cours a changé, il faut appuyer deux fois.
- La FM-1 se rallume avec le dernier projet gardé ou ouvert.
- Dans MIX, seconde page : le glissé et le nombre de voix (Poly, Mono, Legato).
- **MIDI** : canal 10 la première batterie, canaux 2 à 4 les pistes 2 à 4, un autre canal la piste choisie. CC 16 à 19 : les niveaux.

Les projets gardés avec la beta 2 ou la beta 3 s'ouvrent dans la beta 4. L'ancien EQ est converti au plus proche. L'inverse ne marche pas.

