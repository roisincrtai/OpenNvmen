<p align="center"><b>Vidéo de démonstration :</b> <a href="https://youtu.be/LwQSCOnUaLA">https://youtu.be/LwQSCOnUaLA</a></p>

<p align="center"><a href="README.md">English</a> | <b>Français</b> | <a href="README.zh-Hans.md">简体中文</a> | <a href="README.zh-Hant.md">繁體中文</a> | <a href="README.ja.md">日本語</a> | <a href="README.ko.md">한국어</a></p>

<p align="center"><img src="logos/01.svg" alt="Open Nvmen" width="200"></p>

# Open Nvmen

Open Nvmen est un moteur généraliste et open source pour jeux 2D et 3D, écrit de zéro en C++20, avec une application hôte en Swift sur macOS.

## La démo et ce qu'elle teste

La vidéo ci-dessus montre **Resonance** (`samples/resonance`), le premier long test du moteur dans son ensemble. Le moteur l'a filmée lui-même, en direct, sur un Mac Apple M4 avec Metal, en 2500 x 1406 pixels, à une cadence variant de 22 à 48 images par seconde selon les minutes. **Mettez un casque** : le son se déplace tout autour de vous. La vidéo montre la pièce entière, de l'ouverture à la dernière note, en onze minutes et demie.

Vous êtes dans un temple romain en ruine et inondé, au milieu de huit tambours géants, et vous le quittez quatorze fois pour le monde extérieur. Aucune image, aucun modèle ni aucun son n'est chargé depuis un fichier, à part le logo et les caractères du système : tout est calculé.

| Ce qui est testé | Où le voir ou l'entendre |
|---|---|
| **Audio spatial** | tambours, chœur, feu et tonnerre ont chacun leur place autour de l'auditeur ; leur son arrive plus tard avec la distance, change de hauteur au passage et varie quand la tête tourne ; les flammes s'allument l'une après l'autre autour du temple, et leur son en fait le tour avec elles |
| **Musique générée par le code** | une partition écrite de huit mouvements complets, environ 12 000 événements, pour tambours, cloches, chœur, cors et cordes synthétisés, mixée en direct |
| **Eau** | le bassin du temple reflète les tambours, les flammes et le ciel ; la pluie, les gouttes et les coups de tambour y propagent des ondes ; la pleine mer apparaît au crépuscule, à midi, au clair de lune, dans la tempête et à l'aube |
| **Ciel et lumière** | soleil, lune et nuages de la nuit à midi, deux aubes, et des aurores boréales qui se plissent et dérivent entre 95 et 330 km d'altitude |
| **Relief** | 22 km de montagnes éclairées par l'aube, de désert et de prairie, simplifiés avec la distance, sous des ombres solaires à quatre cascades |
| **Forêt** | huit espèces d'arbres qui poussent branche par branche à partir de graines, de hauteur, largeur, inclinaison et âge variés, vertes le matin et dorées en automne |
| **Feu, tempête et espace** | flammes, pluie et éclairs, et une galaxie qui tombe du ciel avec ses météores |
| **Particules** | des mots et des titres se forment à partir de braises, brûlent et se dispersent au vent |
| **Enregistrement** | le moteur écrit son propre MP4, image et son ensemble, pendant l'exécution |

| | |
|---|---|
| <img src="doc/screenshots/resonance-temple.jpg" width="400" alt="Le temple avec ses tambours et ses flammes"> | <img src="doc/screenshots/resonance-northern-lights.jpg" width="400" alt="Aurores boréales au-dessus de sommets sombres"> |
| <img src="doc/screenshots/resonance-forest.jpg" width="400" alt="Une forêt par un matin vert"> | <img src="doc/screenshots/resonance-autumn.jpg" width="400" alt="La même vallée en automne"> |
| <img src="doc/screenshots/resonance-falling-galaxy.jpg" width="400" alt="Une galaxie et des météores tombent au-dessus du temple sous la pluie"> | <img src="doc/screenshots/resonance-storm.jpg" width="400" alt="Éclairs au-dessus d'une mer en pleine tempête"> |
| <img src="doc/screenshots/resonance-moonlit-sea.jpg" width="400" alt="La mer au clair de lune"> | <img src="doc/screenshots/resonance-dawn.jpg" width="400" alt="L'aube sur les montagnes"> |

Ce qui étaye cette démo : `nvmen.sample.resonance.sound` calcule la pièce entière sans périphérique audio et vérifie son niveau sonore, que chaque mouvement est complet et que le son suit la rotation de la tête. Les images ont été jugées à l'œil, sur Metal. La démo n'a pas encore été vérifiée sur OpenGL, et ses tests de programme, `nvmen.sample.resonance.metal` et `.opengl`, n'ont pas encore été exécutés. Pour la lancer, compilez le moteur et ouvrez `build/unsigned/Resonance.app`.

## Starfarer, une heure parmi les étoiles

**Starfarer** (`samples/starfarer`) suit un vaisseau pendant un voyage d'un peu plus d'une heure qui passe par 73 lieux réels : de la Terre, devant les huit planètes, à travers la ceinture d'astéroïdes, la ceinture de Kuiper et le nuage d'Oort, vers d'autres soleils, des nébuleuses, des trous noirs, le centre de la Voie lactée et d'autres galaxies, puis le retour vers une nouvelle aube. Le nom de chaque lieu s'affiche à l'écran, et le journal de bord indique le jour, l'année ou les années-lumière parcourues. Le vaisseau et son journal sont fictifs. Les vues sont composées pour le film et ne sont pas à l'échelle.

- **La caméra** travaille comme au cinéma : elle part d'un point de lumière lointain, survole la coque, rase les nuages et les anneaux, tourne autour du vaisseau, se laisse distancer et regarde en arrière.
- **Le vaisseau** est rendu par lancer de rayons sous Metal : ses plaques polies reflètent le vaisseau lui-même, les planètes, les soleils et les galaxies. `nvmen rays off` le montre sans ces reflets.
- **La musique**, *The Long Light*, est jouée par un orchestre de 60 pistes. Chaque instrument est synthétisé pendant qu'il joue et a sa propre place dans l'espace autour de vous.
- **Les sons** sont calculés à partir du mouvement : moteurs, rochers et tonnerre suivent la vitesse, la distance et la direction, et leur hauteur glisse au passage. L'espace réel est silencieux ; ceci est un film.

| | |
|---|---|
| <img src="doc/screenshots/starfarer-earth.jpg" width="400" alt="Le vaisseau au-dessus de la Terre"> | <img src="doc/screenshots/starfarer-asteroids.jpg" width="400" alt="À travers la ceinture d'astéroïdes"> |
| <img src="doc/screenshots/starfarer-saturn.jpg" width="400" alt="Saturne et ses anneaux"> | <img src="doc/screenshots/starfarer-orion.jpg" width="400" alt="Au ras de la nébuleuse d'Orion"> |
| <img src="doc/screenshots/starfarer-black-hole.jpg" width="400" alt="Au bord d'un trou noir"> | <img src="doc/screenshots/starfarer-galactic-centre.jpg" width="400" alt="Le cœur de la Voie lactée"> |
| <img src="doc/screenshots/starfarer-andromeda.jpg" width="400" alt="La galaxie d'Andromède"> | <img src="doc/screenshots/starfarer-dawn.jpg" width="400" alt="Une nouvelle aube"> |

Ce qui le garantit : `nvmen.sample.starfarer.metal` et `.opengl` lancent le programme, s'arrêtent à huit endroits et vérifient l'image, la synchronisation de la musique et le mouvement de la caméra ; `nvmen.sample.starfarer.sound` calcule la musique sans périphérique audio et la mesure. Ces tests réussissent. Personne n'a encore jugé l'heure entière à l'oreille. Le lancer de rayons est désactivé sous OpenGL. Pour lancer le programme, compilez le moteur et ouvrez `build/unsigned/Starfarer.app`.

## Jurassic, un lever de soleil il y a 150 millions d'années

**Jurassic** (`samples/jurassic`, nouveau : ses images ont été vérifiées une par une, mais personne ne l'a encore regardé en mouvement) est un film animalier de trois minutes et demie. Quatre espèces de dinosaures qui ont réellement vécu ensemble, Brachiosaurus, Stegosaurus, Dryosaurus et Allosaurus, traversent une plaine fluviale parmi les conifères, les fougères arborescentes, les cycas et les prêles. Il ne contient ni modèle téléchargé ni enregistrement.

- **Les animaux** sont créés par le code : os, muscles, peau écailleuse, dents et plaques. Ils marchent en posant chaque pied sur le sol, et leur taille suit les fossiles.
- **Les voix** sont calculées elles aussi, jusqu'au chant de sauterelle connu par une aile fossile. Aucun oiseau ne chante : il n'y en avait presque pas encore.
- **La musique**, *First Light*, est écrite pour ce film et jouée en direct par le même orchestre de 60 pistes que celui de Starfarer. Elle se tait pour le rugissement du chasseur.

| | |
|---|---|
| <img src="doc/screenshots/jurassic-dawn.jpg" width="400" alt="Brume sur la rivière au lever du soleil"> | <img src="doc/screenshots/jurassic-brachiosaurus.jpg" width="400" alt="Un Brachiosaurus vu d'en bas"> |
| <img src="doc/screenshots/jurassic-stegosaurus.jpg" width="400" alt="Un Stegosaurus et ses plaques"> | <img src="doc/screenshots/jurassic-herd.jpg" width="400" alt="Des Dryosaurus au bord de l'eau"> |
| <img src="doc/screenshots/jurassic-eye.jpg" width="400" alt="L'œil d'un Allosaurus"> | <img src="doc/screenshots/jurassic-roar.jpg" width="400" alt="Le chasseur rugit"> |
| <img src="doc/screenshots/jurassic-flight.jpg" width="400" alt="La troupe s'enfuit le long de la rivière"> | <img src="doc/screenshots/jurassic-morning.jpg" width="400" alt="Les géants marchent vers le matin"> |

Ce qui le garantit : `nvmen.sample.jurassic.valley` vérifie la taille des animaux, que les pieds posés ne glissent pas, qu'aucun animal n'en traverse un autre, le trajet de la caméra, les voix et la musique. Il réussit. `nvmen.sample.jurassic.metal` et `.opengl`, qui vérifient les images, n'ont pas encore été lancés. Pour lancer le programme, compilez le moteur et ouvrez `build/unsigned/Jurassic.app`.

## Ce que contient le moteur

Une seule base de code réunit :

- **Deux backends graphiques** : Metal et OpenGL 4.1 derrière une même interface, plus un traceur sur processeur auquel chaque image du GPU est comparée.
- **Rendu en temps réel** : shading à base physique avec surfaces texturées (textures d'albédo, de normales, ORM et émissives, avec mipmaps corrects en sRGB et filtrage anisotrope, chargées avec ImageIO ou calculées par le code pour douze matériaux), éclairage basé sur l'image à partir du ciel précalculé, lumières ponctuelles, spots, rectangles et disques aux couleurs de corps noir dans une grille de lumières en clusters, ombres solaires à quatre cascades avec pénombres douces PCSS, et ombres de spot et en cubemap pour les lumières locales, identiques sur Metal et OpenGL ([doc/render.md](doc/render.md)).
- **Lancer de rayons** : rastérisation, mode hybride (ombres, réflexions et réfraction par lancer de rayons, et un rebond de lumière indirecte) et path tracing complet. Il utilise ses propres hiérarchies de volumes englobants, le lancer de rayons matériel de Metal quand le GPU en dispose, et un débruiteur spatio-temporel. Toute scène 3D peut l'activer avec `scene.tracing` ou la commande `light`, sur Metal et OpenGL : ombres douces du soleil et des lampes, occlusion ambiante, un rebond de lumière indirecte avec un cache de sondes lumineuses, et réflexions, le tout débruité au sein de l'image normale, ou bien une image de toute la scène en path tracing. `nvmen.light.tracing` compare les ombres, l'occlusion, la diffusion des couleurs entre surfaces et les réflexions ainsi tracées à une référence calculée sur le processeur, et les tests GPU y comparent les deux backends ; lors des dernières exécutions, ses tests sur processeur et sur OpenGL ont réussi, et deux vérifications du test Metal ont échoué ([doc/light.md](doc/light.md)).
- **Mondes et effets procéduraux** : terrain, vagues de vent, eau, nuages, atmosphère et scènes spatiales, avec lave, particules, volumes, éclairs, brume de chaleur et fusions de galaxies calculés à partir de petites recettes ; aurores boréales, galaxies qui tombent, flammes, pluie qui dessine des ronds dans l'eau, arbres de huit espèces qui poussent à partir de graines, et mots qui se forment à partir de braises ([doc/effects.md](doc/effects.md)).
- **Systèmes de particules** : émission et recyclage sur GPU, champs de force (attracteurs, tourbillons, curl noise, volumes de vent, traînée), couleur, taille et rotation au fil de la vie, sous-émetteurs à la mort et à la collision, collisions avec des plans, des sphères, des boîtes, des champs de distance et la profondeur de la scène, fumée douce, éclairée et triée en profondeur, avec auto-ombrage, étincelles avec flou de mouvement, fluides de type position-based fluids avec surface en espace écran, gravité à N corps et vol en nuée, sur Metal et OpenGL.
- **Physique** : corps rigides avec contacts, friction et mise en sommeil ; formes composées de n'importe quelles parties convexes ; joints cône-torsion et à six axes avec limites, moteurs et friction ; joints cassables qui indiquent la force qui les a rompus ; ragdolls construits à partir d'un squelette d'animation, qui peuvent devenir inertes ou suivre une animation ; requêtes par rayon, par lancer de forme et par recouvrement, triggers et personnage en capsule ; résolution parallèle des îlots sur le système de jobs, identique au bit près à l'exécution monothread, et lignes de débogage pour les corps, les contacts et les joints ([doc/physics.md](doc/physics.md)).
- **Corps mous** : tissus XPBD avec auto-collision, vent et traînée de l'air, cordes, et volumes de gelée tétraédriques, avec des points fixes et des attaches couplés dans les deux sens aux corps rigides ([doc/physics.md](doc/physics.md)).
- **Physique 2D** : cercles, capsules et polygones arrondis ; joints pivot, glissière, de soudure, de distance et de souris, qui peuvent casser ; mise en sommeil, capteurs, lancers de rayons et de formes ; et un personnage 2D qui gère les pentes, les marches, les plateformes et la poussée ([doc/physics.md](doc/physics.md)).
- **Véhicules** : roues par lancer de rayons avec suspension à ressort et amortisseur, barres antiroulis, pneus à « formule magique » avec glissement et cercle de friction, freins et frein à main, courbe de couple moteur et boîte automatique.
- **Animation** : squelettes, clips, blending et couches, machines à états, cinématique inverse et skinning ([doc/animation.md](doc/animation.md)).
- **Navigation** : comportements de steering, et maillages de navigation construits à partir de triangles et de champs de hauteur (voxélisés, filtrés selon la pente, la hauteur de marche et la hauteur libre, érodés du rayon de l'agent, régions monotones, polygones convexes), découpés en tuiles reconstruites à l'exécution autour des obstacles, avec des liens hors maillage pour les sauts, les échelles et les portes ; requêtes de chemin sur le maillage : A* avec coûts de zone, chemins par algorithme de l'entonnoir à travers les liens hors maillage, lancers de rayons, points les plus proches et déplacements glissant le long des murs ; foules d'agents avec couloirs de chemin, évitement par obstacles de vitesse réciproques, séparation, et sauts, échelles et portes hors maillage ; recherche de chemin sur grille avec A*, jump point search, ligne de vue, lissage et champs de flux, ainsi que des graphes de points de passage ([doc/navigation.md](doc/navigation.md)).
- **IA** : arbres de comportement (séquences et sélecteurs à mémoire et réactifs, nœuds parallèles, décorateurs, blackboard), sélection par utilité avec courbes de réponse, et machines à états, tous chargeables depuis du JSON ([doc/navigation.md](doc/navigation.md)).
- **Le son dans l'espace** : les voix suivent des nœuds, des entités, des lumières, des émetteurs de particules ou la caméra sans aucun code de jeu ; retard dû à la distance, à la vitesse du son, avec effet Doppler issu de ce retard, absorption par l'air, courbes et cônes ; rendu binaural calculé pour le casque ; sources linéaires, surfaciques et le long d'un tracé (rivières, pluie, éclairs) ; premières réflexions des pièces et occlusion par rayons physiques ; tonnerre synthétisé à partir du canal de chaque éclair ([doc/audio.md](doc/audio.md)).
- **Audio spatial synthétisé** : un mixeur avec bus et effets, limites de voix, musique en streaming avec fondus enchaînés, son positionnel 3D, occlusion et zones de réverbération. Les exemples calculent leurs sons dans le code. Des interprétations mesurées peuvent être reconstruites hors ligne à partir de leurs spectres stéréo (`src/audio/spectral.hpp`) ([doc/audio.md](doc/audio.md)).
- **Grandes scènes** : terrain en tuiles de plus en plus grossières avec la distance, et des milliers de plantes ou de pierres dessinées par instanciation, avec des formes plus simples au loin et, sur Metal, uniquement les groupes visibles depuis chaque vue et chaque shadow map ([doc/effects.md](doc/effects.md)).
- **Enregistrement** : tout programme peut se filmer lui-même dans un MP4, image HEVC aux pixels mêmes de la fenêtre avec son mixage final ([doc/control.md](doc/control.md)).
- **Scènes et assets** : entités, composants, hiérarchies de transformations, prefabs, streaming de niveaux, et un lecteur glTF 2.0 avec son propre lecteur JSON ([doc/scene.md](doc/scene.md), [doc/assets.md](doc/assets.md)).
- **Contrôle par socket locale** : chaque programme peut être piloté, inspecté et capturé à l'écran depuis l'outil en ligne de commande `nvmen`. C'est ainsi que les tests font tourner chaque exemple et chaque jeu ([doc/control.md](doc/control.md)).

Rien n'est emprunté. Open Nvmen utilise le C++20 standard, les frameworks système de la plateforme et du code écrit pour ce projet. Le décodage multimédia vient de nxmpeg, un framework compagnon inclus comme sous-module git. Aucun exemple ne contient de fichier de maillage, de texture ou de son : chaque forme, chaque image et chaque son est calculé au démarrage du programme.

## Compilation

Open Nvmen se compile avec CMake seul. Il faut CMake 3.25 et un compilateur C++20 et, sur macOS, Xcode avec Swift 5.9 ou ultérieur. macOS est la première plateforme ; Windows et Linux suivront avec les mêmes interfaces. Clonez avec `--recursive`, ou lancez `git submodule update --init` dans un clone existant, pour que `submodules/nxmpeg` soit présent. Ensuite :

```
cmake --preset default
cmake --build --preset default
ctest --preset default
```

| Preset | Ce qu'il fait |
|---|---|
| `cmake --preset default` | configure un build Xcode dans `build/artifacts` |
| `cmake --build --preset default` | compile la configuration Release |
| `cmake --build --preset debug` | compile la configuration Debug |
| `ctest --preset default` | exécute tous les tests unitaires, d'image et de programme du build Release |

Les exemples et l'outil `nvmen` sont placés dans `build/unsigned` (la variable de cache `NVMEN_RUNNABLE_DIRECTORY` permet de les mettre ailleurs). Open Nvmen se compile aussi au sein d'un autre projet avec `add_subdirectory`.

Les tests de programme ouvrent de vraies fenêtres. Chaque exemple est lancé, piloté et vérifié à travers sa socket de contrôle, sur Metal et sur OpenGL.

## Exemples

Chaque exemple est un programme fenêtré qui tourne en direct : chaque image est de nouveau simulée et dessinée. Chacun démarre sur Metal, ou sur OpenGL avec `--graphics opengl`. Les images ci-dessous sont des captures `nvmen screenshot` prises par les tests de programme, Metal à gauche et OpenGL à droite, d'une scène mise en pause au même instant sur les deux backends ; celles de Resonance se trouvent en haut de cette page.

Chaque exemple joue des sons calculés au démarrage ; rien n'est préenregistré. Les nappes d'ambiance sont sans fin et non en boucle : des prises aléatoires s'enchaînent en fondu, au gré de lentes variations de volume aléatoires, et chaque son ponctuel a 8 à 12 variantes. Dans les exemples 3D (ocean, lake, mountains, volcano, alien-star, battle-station, machine-world et star-battle), un glissement avec le bouton gauche fait tourner la caméra autour de ce qu'elle regarde, pendant qu'elle continue de suivre sa trajectoire. Le défilement ou le pincement zoome, et un clic droit réinitialise la vue. `nvmen view` indique la rotation, et `nvmen view reset` la réinitialise. Les sons ont leurs propres tests, qui réussissent.

| Exemple | Metal | OpenGL |
|---|---|---|
| **ocean** (`samples/ocean`, Ocean.app) : une flotte de navires de la Renaissance (deux galions, une caraque et une caravelle, tous construits par le code) vogue sur des vagues de vent à de multiples échelles. Les navires tanguent et roulent avec la houle, et la mer montre une écume qui se forme et s'estompe, le scintillement du soleil, des nuages à la dérive et un soleil en mouvement<br>*Son :* ressac et vent ; chaque navire porte son propre bruit d'étrave mobile et les craquements de sa coque ; mouettes au-dessus de la caméra | <img src="doc/screenshots/ocean-metal.png" width="400"> | <img src="doc/screenshots/ocean-opengl.png" width="400"> |
| **mountains** (`samples/mountains`, Mountains.app) : les sommets enneigés d'une chaîne de 22 km au fil d'une journée de soleil, avec des nuages à la dérive et leurs ombres mouvantes, de la brume, et un vol lent à travers les vallées<br>*Son :* deux couches de vent mélangées selon l'altitude, avec des rafales sur les crêtes ; un ruisseau de vallée près du sol ; cris lointains de rapaces | <img src="doc/screenshots/mountains-metal.png" width="400"> | <img src="doc/screenshots/mountains-opengl.png" width="400"> |
| **lake** (`samples/lake`, Lake.app) : un lac de montagne reflète ses sommets et ses nuages, avec des rides, des rafales de vent, des averses qui dessinent des ronds dans l'eau et une barque qui dérive au bout de son amarre<br>*Son :* clapotis, chants d'oiseaux et brise légère qui ne se répètent jamais à l'identique ; quand une averse passe, une pluie calculée monte et les oiseaux se calment ; la barque claque et cogne contre l'eau, et le son la suit dans sa dérive | <img src="doc/screenshots/lake-metal.png" width="400"> | <img src="doc/screenshots/lake-opengl.png" width="400"> |
| **volcano** (`samples/volcano`, Volcano.app) : une île volcanique au crépuscule. La lave descend par cinq chenaux jusqu'à la mer et dégage de la vapeur au contact de l'eau. Une fontaine de 3 500 étincelles, des bombes de lave et 5 000 braises flottantes s'élèvent dans un panache de cendres éclairé, des éclairs jaillissent à l'intérieur du panache, et la brume de chaleur ondoie au-dessus du cratère et des coulées, le tout vu depuis une orbite lente<br>*Son :* un grondement grave et du vent ; la lave bouillonne au cratère et crépite le long des coulées ; le tonnerre vient de la position de chaque éclair, retardé par la distance à 343 m/s ; explosions éruptives depuis la bouche du volcan | <img src="doc/screenshots/volcano-metal.png" width="400"> | <img src="doc/screenshots/volcano-opengl.png" width="400"> |
| **storm** (`samples/storm`, Storm.app) : un orage traverse une plaine pluvieuse, entendu depuis la rive d'un étang. Chaque éclair illumine le nuage d'orage de l'intérieur, et son tonnerre, construit à partir du canal de cet éclair, arrive du point le plus proche de l'éclair après le temps que met le son à faire le trajet, puis roule le long de l'éclair. Son test, qui réussit, vérifie le retard, le côté et le mouvement du tonnerre par rapport à chaque éclair | *capture à venir* | *capture à venir* |
| **particles** (`samples/particles`, Particles.app, en cours : il tourne, et certaines de ses vérifications échouent encore) : systèmes de particules sur GPU à état persistant. Les étincelles d'une meuleuse rebondissent sur un mur d'acier et projettent des étincelles plus petites à l'impact ; de la fumée éclairée, avec auto-ombrage, et des braises montent d'un fût enflammé ; l'eau d'une rupture de barrage se stabilise dans une cuve et est dessinée comme une surface liquide réfringente ; et une tempête de 200 000 grains de poussière passe en tourbillonnant dans le vent | *capture à venir* | *capture à venir* |
| **alien-star** (`samples/alien-star`, AlienStar.app) : une étoile orange à la surface pulsante, avec une couronne et sept protubérances de plasma ; une géante gazeuse à bandes et à anneaux, avec une lune rocheuse ; une ceinture d'astéroïdes en douze parties ; et une nébuleuse et un champ d'étoiles avec bloom et lens flare<br>*Son :* un bourdon grave ; un rugissement de plasma qui croît près de l'étoile ; la géante à anneaux bourdonne en se déplaçant ; musique spatiale calme | <img src="doc/screenshots/alien-star-metal.png" width="400"> | <img src="doc/screenshots/alien-star-opengl.png" width="400"> |
| **battle-station** (`samples/battle-station`, BattleStation.app) : une station spatiale de la taille d'une lune, bardée de machinerie, avec une tranchée équatoriale, des nervures méridiennes, des milliers de blocs en surface et une couronne polaire dont la lentille, le cœur et le faisceau de plasma pulsent pendant la charge. Des vaisseaux de patrouille tournent autour d'elle devant une planète dotée d'une atmosphère. La caméra plonge dans la tranchée, longe une nervure et passe au-dessus du pôle<br>*Son :* un bourdonnement spatial ; un sifflement de réacteur qui monte avec la charge de 30 secondes du faisceau ; un bruit de moteur sur les dix vaisseaux de patrouille ; musique spatiale calme | <img src="doc/screenshots/battle-station-metal.png" width="400"> | <img src="doc/screenshots/battle-station-opengl.png" width="400"> |
| **machine-world** (`samples/machine-world`, MachineWorld.app) : une planète faite de machinerie sous une atmosphère, qui tourne en une journée de deux minutes. Elle a une ville de tours, des jointures lumineuses, des engrenages en rotation, des plaques coulissantes et des pistons, des tuyaux et des balises, et une lune en orbite. Le vol part de l'orbite, descend entre les tours et remonte, et les détails apparaissent selon l'altitude<br>*Son :* un bourdonnement d'usine qui s'efface avec l'altitude à mesure que l'air des hauteurs s'impose ; de grandes roues qui grincent sur place ; musique spatiale calme | <img src="doc/screenshots/machine-world-metal.png" width="400"> | <img src="doc/screenshots/machine-world-opengl.png" width="400"> |
| **star-battle** (`samples/star-battle`, StarBattle.app) : deux flottes de 16 chasseurs chacune et leurs vaisseaux capitaux protégés par des boucliers s'affrontent au-dessus d'une planète. Les chasseurs volent en formation, puis poursuivent, esquivent et zigzaguent grâce à des comportements de steering, et visent en anticipant la trajectoire de leur cible. Les tirs touchent selon des tests de rayon, les boucliers ondulent là où ils sont frappés, et les chasseurs explosent en débris puis sont relancés. La caméra alterne entre plans de poursuite, par-dessus l'épaule, en orbite et sur les vaisseaux capitaux<br>*Son :* tirs des chasseurs et détonations des tourelles depuis leur point de départ ; explosions à leur position ; la hauteur du son des moteurs des quatre chasseurs les plus proches varie avec la vitesse ; les vaisseaux capitaux bourdonnent ; musique d'action | <img src="doc/screenshots/star-battle-metal.png" width="400"> | <img src="doc/screenshots/star-battle-opengl.png" width="400"> |
| **collision** (`samples/collision`, Collision.app, en cours : il tourne, et certaines de ses vérifications échouent encore) : deux galaxies spirales se croisent, projettent des queues et des ponts de marée, et fusionnent. Leurs 1,5 million d'étoiles sont simulées sur le GPU comme des particules test dans le halo, le bulbe et le disque de l'une et de l'autre. De vieilles étoiles jaunes et de jeunes étoiles bleues, des nœuds roses de formation d'étoiles, des bandes de poussière et un bulbe HDR avec bloom se détachent sur un champ d'étoiles peuplé de galaxies lointaines. Faire glisser une galaxie à la souris la déplace, et ses étoiles suivent selon la dynamique ; un glissement dans le vide fait tourner la vue, le défilement zoome, et R recommence. Il répond à `merger` et `audio`<br>*Son :* un bourdon grave et un grondement sous les galaxies, avec une seconde nappe tonale dont le volume et la hauteur montent avec les contraintes de marée de la fusion, si bien que le son s'amplifie quand les galaxies se déchirent l'une l'autre et s'apaise quand le vestige se relaxe | <img src="doc/screenshots/collision-metal.png" width="400"> | <img src="doc/screenshots/collision-opengl.png" width="400"> |
| **palace** (`samples/palace`, Palace.app) : un atrium romain rendu par lancer de rayons, avec des colonnes corinthiennes cannelées, un impluvium aux eaux ridées sous une ouverture du toit, des murs à fresques, un sol de marbre, des braseros de bronze vacillants et des cyprès au-delà des arches. Le soleil traverse le ciel pendant que la caméra avance. Il passe de la rastérisation au mode hybride ou au path tracing avec `light mode` ; les images montrent le mode hybride<br>*Son :* l'eau de l'impluvium, des oiseaux de jardin, des braseros qui crépitent, une brise légère et un thème calme | <img src="doc/screenshots/light-palace-hybrid-metal.png" width="400"> | <img src="doc/screenshots/light-palace-hybrid-opengl.png" width="400"> |
| **pharaoh** (`samples/pharaoh`, Pharaoh.app) : un temple égyptien rendu par lancer de rayons. À l'extérieur, dans la lumière de fin d'après-midi, se dressent des pylônes ornés de frises en relief, des colosses et des obélisques, parmi des palmiers qui se balancent et des personnages qui marchent. La caméra monte ensuite dans une salle hypostyle aux colonnes papyriformes, avec un plafond étoilé, des bassins de lotus et un trône doré, éclairée par des lampes et par des rais de soleil tombant de fentes du toit. Les images montrent l'extérieur du temple en mode rastérisation<br>*Son :* vent du désert, lampes à huile, bassins de lotus et un thème en mode phrygien dominant | <img src="doc/screenshots/pharaoh-metal.png" width="400"> | <img src="doc/screenshots/pharaoh-opengl.png" width="400"> |
| **resonance** (`samples/resonance`, Resonance.app) : l'audio spatial sous la forme d'une suite de onze minutes, conçue pour le casque. L'auditeur se tient dans un temple rond, inondé et en ruine, ouvert sur le ciel de tous côtés, avec autour de lui huit tambours géants, des lampes à flamme suspendues, un anneau de feu et un chœur dans la galerie, et il le quitte quatorze fois : sous des aurores boréales, au-dessus de la mer au crépuscule, à travers un matin vert, le long de crêtes réchauffées par l'aube, au-dessus d'un désert, en descendant une vallée de feux d'alarme, au-dessus d'une mer à midi puis d'une autre au clair de lune, à travers un soir d'automne, devant des sommets roux au premier soleil, à travers une tempête en mer, vers l'aube, au-dessus de la mer du matin et enfin sur une eau calme dans la lueur du soleil levant. Pendant la tempête, une galaxie tombe du ciel derrière le dôme brisé du temple. Les mots de l'ouverture et les titres des mouvements se forment à partir de braises, puis s'envolent. Huit mouvements (Fire (le feu), Drums (les tambours), Beacons (les feux d'alarme), Oath (le serment), Bells (les cloches), Storm (la tempête), Dawn (l'aube), Grace (la grâce)) montent chacun vers un point culminant et s'achèvent avant que le suivant commence. La pluie ne tombe que dans deux épisodes, et le dernier mouvement est calme : la tempête est finie, l'aube luit, et un chœur chante la pièce jusqu'à sa fin. Tourner la tête, par glissement, fait tourner le son avec elle. L'ouverture affiche le nom du moteur en capitales romaines, demande de mettre un casque et lance un compte à rebours. Chaque exécution lancée depuis le début est enregistrée dans un MP4 dans Téléchargements, aux pixels mêmes de la fenêtre et avec le son ; `--record off` désactive cet enregistrement<br>*Son :* tout est synthétisé : tambours, cloches, chœur, cors, cordes, feu, eau, vent et tonnerre, placés dans l'espace avec retard, Doppler, filtrage lié à la tête et réverbération de salle | <img src="doc/screenshots/resonance-temple.jpg" width="400"> | *pas encore vérifié* |
| **starfarer** (`samples/starfarer`, Starfarer.app) : le voyage d'un vaisseau, un peu plus d'une heure et 73 lieux, de la Terre à la galaxie d'Andromède et retour, filmé par des caméras en mouvement ; décrit plus haut. Il répond à `voyage` et `rays`<br>*Son :* un orchestre de 60 pistes synthétisé en direct, et des moteurs, des rochers et du tonnerre calculés selon la vitesse, la distance et la direction | <img src="doc/screenshots/starfarer-andromeda.jpg" width="400"> | <img src="doc/screenshots/starfarer-opengl.jpg" width="400"> |
| **jurassic** (`samples/jurassic`, Jurassic.app, nouveau : pas encore regardé en mouvement) : seize dinosaures de quatre espèces dans une plaine fluviale au lever du soleil, filmés en quinze plans ; décrit plus haut. Il répond à `valley`<br>*Son :* une partition de 60 pistes synthétisée en direct, des voix d'animaux calculées, des pas selon le poids, des sauterelles et la rivière | <img src="doc/screenshots/jurassic-herd.jpg" width="400"> | *capture à venir* |
| **soundscape** (`samples/soundscape`, Soundscape.app) : audio spatial. Un bourdon synthétisé tourne autour de l'auditeur avec effet Doppler et se trouve occulté quand il passe derrière un mur ; des carillons sonnent toutes les quatre secondes sur une nappe de vent calculée et un thème calculé sur le bus de musique, dans une zone de réverbération, et des vumètres affichent chaque bus. Il répond à `audio` et `scene`, et son test vérifie les vumètres de tous les bus | <img src="doc/screenshots/soundscape-metal.png" width="400"> | <img src="doc/screenshots/soundscape-opengl.png" width="400"> |
| **hello** (`samples/hello`, Hello.app) : le plus petit programme, une image 2D de deux triangles<br>*Son :* un thème calme et un carillon | <img src="doc/screenshots/hello-metal.png" width="400"> | <img src="doc/screenshots/hello-opengl.png" width="400"> |

### Lancer de rayons

Les exemples palace et pharaoh dessinent la même scène de trois façons, au choix avec `nvmen light mode` : raster (premier impact, sans ombres), hybrid (ombres et réflexions par lancer de rayons et un rebond, débruités) et path (path tracing complet, qui converge au fil des images).

| | Raster | Hybrid | Path |
|---|---|---|---|
| palace, Metal | <img src="doc/screenshots/light-palace-raster-metal.png" width="260"> | <img src="doc/screenshots/light-palace-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-palace-path-metal.png" width="260"> |
| palace, OpenGL | <img src="doc/screenshots/light-palace-raster-opengl.png" width="260"> | <img src="doc/screenshots/light-palace-hybrid-opengl.png" width="260"> | <img src="doc/screenshots/light-palace-path-opengl.png" width="260"> |
| pharaoh, salle, Metal | <img src="doc/screenshots/light-pharaoh-hall-raster-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-hall-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-hall-path-metal.png" width="260"> |
| pharaoh, extérieur, Metal | <img src="doc/screenshots/pharaoh-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-outside-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-outside-path-metal.png" width="260"> |

Chaque fenêtre affiche sa fréquence d'images dans le coin supérieur gauche. `nvmen overlay off` la masque, et elle n'apparaît jamais dans une capture d'écran.

Fréquence d'images en direct sur un écran à 60 Hz, lue avec `nvmen status` (`fps` et `gpu_ms`) sur un Mac Apple M4 qui exécutait aussi d'autres tâches. Resonance a été mesuré le 24 décembre 2026 en 1250x703 points (2500x1406 pixels), Starfarer le 29 décembre 2026 en 960x540 points (1920x1080 pixels) pendant que deux autres programmes utilisaient la même puce graphique, et les autres le 23 décembre 2026 en 1280x720 points :

| Exemple | Metal | OpenGL |
|---|---|---|
| ocean | 60 fps, GPU 7,5 à 11,5 ms | 58 à 60 fps, GPU 11 à 13 ms |
| mountains | 60 fps, GPU 7 à 10 ms | 59 à 60 fps, GPU 10 à 11,5 ms |
| lake | 60 fps, GPU 3,5 à 13 ms | 60 fps, GPU 10,5 à 12,5 ms |
| hello | 60 fps, GPU 0,3 ms | 60 fps, GPU 0,2 ms |
| resonance, au-dessus de la mer | 60 fps, GPU 14 à 15 ms | non mesuré |
| resonance, au-dessus des terres | 26 à 47 fps, GPU 14 à 36 ms | non mesuré |
| resonance, dans le temple | 24 à 32 fps, GPU 26 à 49 ms | non mesuré |
| starfarer | 26 à 60 fps, GPU 14 à 40 ms | non mesuré |

## Jeux

Les jeux de démonstration montrent ce que le moteur peut faire dans un jeu complet : gameplay, physique, effets et son synthétisé réunis. Comme les exemples, ils calculent tout ce qu'ils affichent et jouent.

| Jeu | Commandes | Metal | OpenGL |
|---|---|---|---|
| <img src="games/saltmere/icon.svg" width="48" align="left"> **Saltmere** (`games/saltmere`, Saltmere.app, en cours : sa version la plus récente n'a pas encore été exécutée) : un jeu à la troisième personne sur une île. Un randonneur animé par skinning, avec cinématique inverse des pieds et contrôleur de personnage physique, parcourt une île procédurale de 700 m pour ramasser dix flotteurs de pêche en verre et allumer le feu du sommet avant le coucher du soleil. L'île a une mer aux vagues de vent avec de l'écume sur le rivage, un soleil qui va de l'après-midi au crépuscule puis des étoiles à la nuit tombée, et des particules de feu, de fumée et de braises. La côte est faite de sable, d'herbe rase et de roche fissurée couverte de lichen, tous texturés, avec des touffes d'herbe et des galets de plage, et le randonneur porte des vêtements en ripstop avec des plis. Tous les sons sont calculés : ressac au rivage le plus proche, vent qui monte avec l'altitude, oiseaux le jour et grillons au crépuscule, bruits de pas sur le sable, l'herbe, la roche ou l'eau, tintements de verre et musique adaptative. Il répond à `game`, `game start` et `game demo on` ou `off` | W, A, S et D déplacent le personnage ; Maj fait courir ; Espace fait sauter ; Entrée démarre ; les flèches tournent et inclinent la caméra ; P met en pause. Un glissement fait tourner la caméra autour du personnage, et le défilement ou le pincement zoome | <img src="doc/screenshots/saltmere-metal.png" width="300"> | <img src="doc/screenshots/saltmere-opengl.png" width="300"> |
| <img src="games/dustline/icon.svg" width="48" align="left"> **Dustline** (`games/dustline`, Dustline.app, en cours : il tourne, et certaines de ses vérifications échouent encore) : une spéciale de rallye sur gravier. Deux tours dans une ancienne carrière de calcaire contre un chrono de six minutes, dans une compacte à hayon à quatre roues motrices fondée sur le véhicule à lancer de rayons (suspension, glissement des pneus, boîte à six rapports). Les bottes de paille, les barils de pétrole, les palettes et les clôtures à poteaux et lisses sont des corps rigides sur des joints cassables, et les renverser rapporte des points. La poussière, les projections de gravier, les étincelles et les éclats de bois sont des particules GPU. Le moteur, le sifflement de la boîte, le gravier et les chocs sont synthétisés | W accélère ; S freine et recule ; A et D dirigent la voiture ; Espace est le frein à main ; R remet la voiture en piste ; C change de caméra ; Entrée démarre ; P met en pause. Un glissement fait tourner la caméra autour de la voiture, et le défilement zoome | *capture à venir* | *capture à venir* |
| <img src="games/farlight/icon.svg" width="48" align="left"> **Farlight** (`games/farlight`, Farlight.app, en cours : il tourne, et certaines de ses vérifications échouent encore) : combat spatial. Vous défendez une station annulaire en rotation au-dessus d'une planète océan contre cinq vagues de pillards : des skiffs et des lanciers armés de missiles. Les pillards volent avec le steering du module de navigation ; les épaves se brisent en corps rigides qui rebondissent sur l'anneau en apesanteur ; les explosions sont faites de feu, de fumée et d'étincelles sur GPU, avec une lumière ponctuelle chacune. Tous les sons sont synthétisés et placés dans l'espace. Les ombres sont rastérisées, pas en lancer de rayons | les flèches commandent le tangage et le lacet ; A et D le roulis ; W et S règlent les gaz ; Espace tire au canon ; X tire un missile ; Z choisit la cible suivante ; C change de vue ; Entrée démarre ; P met en pause. Un glissement fait tourner la caméra autour du vaisseau, et le défilement zoome | *capture à venir* | *capture à venir* |
| <img src="games/tidewick/icon.svg" width="48" align="left"> **Tidewick** (`games/tidewick`, Tidewick.app, en cours : il tourne, et certaines de ses vérifications échouent encore) : un allumeur de réverbères traverse une ville portuaire trempée de pluie par une nuit d'orage, au long de cinq nuits : The Quay (le quai), The Slate Roofs (les toits d'ardoise), The Cannery (la conserverie), The Cliff Stair (l'escalier de la falaise) et The Lighthouse (le phare). Il dispose d'un manteau pour planer, d'un grappin et d'une lanterne révélatrice. Les becs de gaz sont des points de contrôle, les fioles d'huile rapportent des points (une vie supplémentaire toutes les 100), et des crabes de rivage, des anguilles d'égout bondissantes, des marcheurs de fer en cloche de plongée et des papillons de lampe barrent la route, jusqu'au boss Dredgemaw, dont il faut piétiner quatre fois la pince coincée. Tous les graphismes, la musique et les sons sont calculés par le code ; le seul fichier est son icône. Ses tests sont `nvmen.game.tidewick.metal` et `.opengl` | les flèches ou A et D déplacent le personnage ; Espace ou Z fait sauter, et le maintenir en l'air fait planer ; Maj fait courir ; X ou C lance le grappin, haut ou W et bas ou S raccourcissent et allongent la corde, et sauter la lâche ; P ou Échap met en pause ; Entrée confirme ; le stick d'une manette le déplace aussi. En jeu, un clic gauche lance le grappin vers le pointeur ou le lâche ; dans les menus, le survol sélectionne et le clic valide | *capture à venir* | *capture à venir* |
| <img src="games/platformer/icon.svg" width="48" align="left"> **Sorrel** (`games/platformer`, Platformer.app, en cours : il tourne, et certaines de ses vérifications échouent encore) : le voyage de retour d'un renard roux, en quatre niveaux, à travers une forêt au crépuscule, une grotte de cristal, un torrent de montagne et une ruine éclairée aux torches où attend un sanglier à la fin, avec une carte du sentier, des points de contrôle, une scène de fin et un générique. Tout est peint et sonorisé par le code | gauche et droite ou A et D déplacent le personnage ; Maj ou X fait courir ; Espace, haut, W ou Z fait sauter ; Échap ou P met en pause ; R recommence. La souris clique sur les boutons des écrans de titre, de carte, de pause et de générique | *capture à venir* | *capture à venir* |

Chaque nouveau jeu sous `games/` sera présenté ici avec ses commandes et ses captures d'écran.

## Piloter un programme depuis la ligne de commande

Chaque programme construit avec Open Nvmen écoute sur une socket Unix locale qui porte le nom de sa session, et l'outil `nvmen` communique avec lui par cette socket. Une requête est une ligne de texte et la réponse est une ligne de JSON. Chaque programme répond à `status`, `screenshot`, `pixel`, `resize`, `key` et `quit`. Les scènes répondent aussi à `pause`, `resume`, `time`, `step`, `camera`, `sun` et `features`, les canvas répondent à `pause`, `resume`, `time` et `step`, et les exemples en lancer de rayons répondent à `light`.

```
build/unsigned/Ocean.app/Contents/MacOS/Ocean --session demo --graphics opengl &
build/unsigned/nvmen --session demo status
build/unsigned/nvmen --session demo pause
build/unsigned/nvmen --session demo screenshot ocean.png
build/unsigned/nvmen --session demo quit
```

Les programmes acceptent `--session NAME`, `--graphics metal|opengl`, `--size WIDTHxHEIGHT`, `--resolution points|retina` et `--render-scale full|adaptive`. Les commandes, les options et les réponses sont décrites dans [doc/control.md](doc/control.md).

## Organisation du dépôt

```
CMakeLists.txt      définition du build (autonome ou via add_subdirectory)
CMakePresets.json   les presets de configuration, de compilation et de test
src/                le moteur, un dossier par module
samples/            de petits programmes qui montrent et testent le moteur
games/              les jeux de démonstration, chacun avec sa propre icône
tests/              tests unitaires, d'image et de programme
doc/                conception, guides et captures d'écran
logos/              le logo du moteur, seul ; son nom en capitales romaines gravées est un fichier à part
scripts/macos/      deploy.sh, qui signe et empaquette les applications compilées (cibles cmake nvmen_sign et nvmen_deploy)
submodules/nxmpeg   le framework multimédia avec lequel l'audio est décodé
```

## Documentation (en anglais)

| Document | Contenu |
|---|---|
| [architecture.md](doc/architecture.md) | la conception : modules, dépendances, règles, tests et ordre de compilation |
| [core.md](doc/core.md) | mémoire, jobs, conteneurs, noms, nombres, journalisation, réflexion, sérialisation, fichiers et temps |
| [scene.md](doc/scene.md) | entités, composants, transformations, caméras, lumières, prefabs, streaming et format de scène |
| [render.md](doc/render.md) | shading en temps réel, textures, lumières, grille de lumières et ombres |
| [text.md](doc/text.md) | polices vectorielles : lecture des contours, lettres à toute taille, lignes de texte |
| [assets.md](doc/assets.md) | le lecteur glTF 2.0 et la préparation des maillages |
| [animation.md](doc/animation.md) | clips, poses, blending, machines à états, cinématique inverse et skinning |
| [physics.md](doc/physics.md) | corps rigides, collisions, joints, requêtes, triggers, personnage, ragdolls et véhicules |
| [navigation.md](doc/navigation.md) | steering, maillages de navigation, requêtes de chemin, foules, recherche sur grille et prise de décision |
| [light.md](doc/light.md) | lancer de rayons, path tracing, débruiteur et exemples palace et pharaoh |
| [effects.md](doc/effects.md) | phénomènes naturels calculés à partir de recettes, lettrage, arbres et systèmes de particules |
| [audio.md](doc/audio.md) | mixeur, sons, musique, son spatial et binaural, réverbération et partition de Resonance |
| [control.md](doc/control.md) | sessions, socket de contrôle, toutes les commandes, enregistrement et outil `nvmen` |

## Licence

MIT. Voir [LICENSE](LICENSE).
