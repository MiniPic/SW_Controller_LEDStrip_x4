# Contrôleur LED ×4 sACN

Firmware PlatformIO pour Teensy 4.1 avec Ethernet natif. Les quatre sorties 800 kHz sont pilotées en parallèle par OctoWS2811 (DMA), sur les broches 2 à 5. Chaque sortie accepte jusqu’à 800 LED RGB ou RGBW, dans l’une des 6 ou 24 permutations de couleurs. Une longueur de 0 désactive la sortie.

## Configuration et documentation

En sortie d’usine, le contrôleur utilise le DHCP et rejoint les groupes multicast associés à son patch. Le moniteur série USB à 115200 bauds affiche l’ID DIP au démarrage et l’adresse Ethernet. Ouvrir `http://<adresse-ip>/` ou `http://<nom-du-contrôleur>.local/` sur un réseau qui résout mDNS. L’ID affiché sur le portail est la somme des interrupteurs sur ON, avec les poids 1, 2, 4 et 8 pour les DIP 1 à 4. L’ID va de 0 à 15. Après un changement des DIP, actualiser la page pour lire la nouvelle valeur.

La page permet de configurer le nom, le DHCP ou l’IPv4 fixe (adresse, masque, passerelle, DNS), la réception multicast et les quatre départs. L’enregistrement persiste en EEPROM et fait redémarrer le contrôleur. En IP fixe, le DNS secondaire est utilisé lorsque le DNS primaire n’est pas renseigné (`0.0.0.0`). Le lien **Documentation** (route `/documentation`) affiche le patch actif, avec l’adresse des trois canaux de contrôle et la table des effets.

## Patch par défaut

| Départ | Broche | Univers | Adresse du premier pixel | Nombre | Type | Ordre sur le fil |
| --- | ---: | ---: | ---: | ---: | --- | --- |
| 1 | 2 | 1 | 1 | 60 | RGB | GRB |
| 2 | 3 | 1 | 244 | 60 | RGB | GRB |
| 3 | 4 | 2 | 1 | 60 | RGB | GRB |
| 4 | 5 | 2 | 244 | 60 | RGB | GRB |

Pour chaque pixel, le pupitre envoie Dimmer, Rouge, Vert, Bleu, puis Blanc en RGBW. Après le dernier pixel viennent trois canaux par départ, dans l’ordre **Strobe, Effet, Vitesse**. Au-delà du canal 512, le patch continue au canal 1 de l’univers suivant, y compris au milieu d’un pixel ou des canaux de contrôle.

Le strobe plein (11 à 128) et le strobe par pixel (129 à 254) font des flashs d’environ 100 ms à basse fréquence, raccourcis à haute fréquence. La durée visible dépend du temps de transfert des rubans.

Le canal Effet répartit les modes sur 0 à 255, par plages de deux ou trois valeurs. La première plage (0 à 2) conserve les couleurs DMX. Les effets 1D intégrés reprennent les identifiants et noms du [catalogue WLED](https://kno.wled.ge/features/effects/). Ils sont implémentés pour le Teensy, avec des rendus adaptés à ce patch. Le dimmer de chaque pixel limite le résultat, y compris pour les effets qui génèrent leurs couleurs. Le canal vitesse fige l’animation à 0 et l’accélère de 1 à 255. La documentation embarquée donne le tableau des plages DMX et leur identifiant WLED correspondant.

Le contrôleur accepte les trames sACN IPv4 sur UDP 5568. Sans trame valide pendant 2,5 s ou à la fin explicite du flux, les canaux de l’univers concerné sont remis à zéro.

## Compiler

```powershell
pio run -e teensy41
```

Le voyant de la broche 22 indique une adresse Ethernet active et celui de la broche 21 signale l’activité sACN.
