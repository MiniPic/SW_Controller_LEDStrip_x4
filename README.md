# Contrôleur LED sACN

Firmware PlatformIO pour Teensy 4.1 avec Ethernet natif. Les départs RGB et RGBW transmettent à 800 kHz. Lorsque tous les départs actifs font au plus 240 octets chacun (80 LED RGB ou 60 LED RGBW), le firmware les pilote séparément avec NeoPixel et traite le réseau entre deux envois. Au-delà, il utilise le DMA parallèle OctoWS2811. La cadence cible est de 44 trames/s sur les départs actifs, même avec des données sACN fixes. Le profil `teensy41` cible le PCB à quatre sorties. Le profil `teensy41_x8` cible le PCB à huit sorties. Chaque sortie accepte jusqu’à 800 LED RGB ou RGBW, dans l’une des 6 ou 24 permutations de couleurs. Une longueur de 0 désactive la sortie.

## Configuration et documentation

En sortie d’usine, le contrôleur utilise le DHCP et rejoint les groupes multicast associés à son patch. Le moniteur série USB à 115200 bauds affiche l’ID DIP au démarrage et l’adresse Ethernet. Ouvrir `http://<adresse-ip>/` ou `http://<nom-du-contrôleur>.local/` sur un réseau qui résout mDNS. L’ID affiché sur le portail est la somme des interrupteurs sur ON, avec les poids 1, 2, 4 et 8 pour les DIP 1 à 4. L’ID va de 0 à 15. Après un changement des DIP, actualiser la page pour lire la nouvelle valeur.

La page permet de configurer le nom, le DHCP ou l’IPv4 fixe (adresse, masque, passerelle, DNS), la réception multicast et chaque départ. L’enregistrement persiste en EEPROM et fait redémarrer le contrôleur. En IP fixe, le DNS secondaire est utilisé lorsque le DNS primaire n’est pas renseigné (`0.0.0.0`). Le lien **Documentation** (route `/documentation`) affiche le patch actif, avec l’adresse des trois canaux de contrôle et la table des effets.

## Patch par défaut

| Départ | Broche | Univers | Adresse du premier pixel | Nombre | Type | Ordre sur le fil |
| --- | ---: | ---: | ---: | ---: | --- | --- |
| 1 | 2 | 1 | 1 | 60 | RGB | GRB |
| 2 | 3 | 1 | 244 | 60 | RGB | GRB |
| 3 | 4 | 2 | 1 | 60 | RGB | GRB |
| 4 | 5 | 2 | 244 | 60 | RGB | GRB |
| 5 (x8) | 6 | 3 | 1 | 60 | RGB | GRB |
| 6 (x8) | 9 | 3 | 244 | 60 | RGB | GRB |
| 7 (x8) | 32 | 4 | 1 | 60 | RGB | GRB |
| 8 (x8) | 33 | 4 | 244 | 60 | RGB | GRB |

Le premier démarrage du profil x8 reprend une configuration x4 sauvegardée si elle existe. Les départs 5 à 8 sont alors désactivés jusqu’à ce qu’on leur attribue un nombre de LED. Sur une carte neuve, le patch du tableau s’applique. Le profil x8 enregistre ses réglages dans une zone EEPROM distincte.

Pour chaque pixel, le pupitre envoie Dimmer, Rouge, Vert, Bleu, puis Blanc en RGBW. Après le dernier pixel viennent trois canaux par départ, dans l’ordre **Strobe, Effet, Vitesse**. Au-delà du canal 512, le patch continue au canal 1 de l’univers suivant, y compris au milieu d’un pixel ou des canaux de contrôle.

Le strobe plein (11 à 128) et le strobe par pixel (129 à 254) font des flashs d’environ 100 ms à basse fréquence, raccourcis à haute fréquence. La durée visible dépend du temps de transfert des rubans.

Le canal Effet répartit les modes sur 0 à 255, par plages de deux ou trois valeurs. La première plage (0 à 2) conserve les couleurs DMX. Les effets 1D intégrés reprennent les identifiants et noms du [catalogue WLED](https://kno.wled.ge/features/effects/). Ils sont implémentés pour le Teensy, avec des rendus adaptés à ce patch. Le dimmer de chaque pixel limite le résultat, y compris pour les effets qui génèrent leurs couleurs. Le canal vitesse fige l’animation à 0 et l’accélère de 1 à 255. La documentation embarquée donne le tableau des plages DMX et leur identifiant WLED correspondant.

Le contrôleur accepte les trames sACN IPv4 sur UDP 5568. Sans trame valide pendant 2,5 s ou à la fin explicite du flux, les canaux de l’univers concerné sont remis à zéro.

## Câblage de la révision x8

Sur le schéma x4 (feuillet MCU), les GPIO 6, 9, 32 et 33 sont libres. Les utiliser pour les signaux DATA des départs 5 à 8, dans cet ordre. Chaque départ ajoute un étage DATA à translation 3,3 V vers 5 V, comme sur le feuillet CHANNEL. La protection de signal et le dimensionnement de l’alimentation sont à vérifier pour la nouvelle révision. Le pont par lequel le canal 1 alimente la logique (R17) est propre à ce canal sur le schéma x4. Les retours POWER_OK n’entrent pas dans le firmware.

Avec huit départs de 60 LED RGB, le pilote NeoPixel passe environ 14,4 ms à transmettre les huit trames sur une période cible de 22,7 ms. Pour les rubans longs, la transmission DMA a lieu en parallèle et sa durée dépend du départ le plus long en octets. À 800 LED par départ, compter environ 24 ms de données en RGB ou 32 ms en RGBW, plus le temps de verrouillage et de préparation de la trame. Le plafond théorique à 44 trames/s, pour le départ le plus long, est d’environ 747 LED RGB ou 560 LED RGBW. La cadence réelle dépend aussi du temps de rendu et de la charge réseau. Le profil x8 accepte jusqu’à 72 univers sACN distincts pour le patch, y compris les décalages d’adresse. Les performances maximales restent à mesurer sur la carte équipée.

## Activation du translateur DATA

Raccorder **GPIO 28** du Teensy 4.1 à **OE** du TXS0108E (actif à l’état haut). Ajouter un pull-down de **10 kΩ** entre OE et GND pour maintenir le translateur désactivé pendant le reset, avec une masse commune. L’entrée OE doit être pilotée dans le domaine 3,3 V. Sur un module où OE est déjà relié directement à une alimentation, retirer cette liaison avant de raccorder le GPIO.

Le firmware tient OE à 0 pendant l’initialisation. Il lève OE à la fin de `setup()` après la configuration des départs et le lancement d’Ethernet, puis laisse DATA bas au moins 350 µs avant la première trame. L’obtention d’une adresse DHCP se poursuit en arrière-plan. Un redémarrage demandé par le portail remet OE à 0.

## Compiler

```powershell
pio run -e teensy41       # Carte à quatre sorties
pio run -e teensy41_x8    # Carte à huit sorties
```

Le voyant de la broche 22 indique une adresse Ethernet active et celui de la broche 21 signale l’activité sACN.
