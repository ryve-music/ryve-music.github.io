# Les firmwares de mes vidéos

Les firmwares des tutos de [@ryve.music](https://www.tiktok.com/@ryve.music), à installer sur un M-VAVE FM-1 depuis le navigateur.

Le site : **https://ryve-music.github.io/**

| Firmware | Version | Type | Code |
| --- | --- | --- | --- |
| [RACK](https://ryve-music.github.io/#rack) | bêta 4.2 | Groovebox façon Ableton, quatre pistes ([mode d'emploi](https://ryve-music.github.io/mode-emploi.html)) | [`sources/rack`](sources/rack) |
| [Chaîne du son](https://ryve-music.github.io/#chaine-du-son) | 4.4 | Tuto en huit étapes | [`sources/chaine-du-son`](sources/chaine-du-son) |
| [Chowning](https://ryve-music.github.io/#chowning) | 1.0 | Expérience | [`sources/chowning`](sources/chowning) |

> Firmwares non officiels, sans lien avec M-VAVE ni Ableton et sans garantie. Sauvegarde tes presets avant d'installer.

## Compiler

Avec [fm1-base](https://github.com/charlesvestal/fm1-base), non modifié, au commit `146c05c` :

```sh
git clone --recurse-submodules https://github.com/charlesvestal/fm1-base
cd fm1-base && git checkout 146c05c && git submodule update
tools/setup_toolchain.sh
cp -r ../ryve-music.github.io/sources/chaine-du-son .
python3 tools/build.py chaine-du-son --release 4.4
```

RACK se compile avec fm1-base au commit `ef33f45` : `python3 tools/build.py rack`.

## Licence et crédits

MPL-2.0 (`LICENSE`). Construit sur fm1-base de Charles Vestal et felucca-bsp, issus de Felucca de Leo Kuroshita (Hügelton Instruments). Le détail des composants est dans [LICENSING.md](https://github.com/charlesvestal/fm1-base/blob/main/LICENSING.md). Police Barlow : SIL Open Font License (`fonts/OFL.txt`).
