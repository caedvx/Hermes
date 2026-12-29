# Third-party parts

| Part | Licence | Where |
|---|---|---|
| Qt 6 (Core, Gui, Network, Sql, Quick) | LGPL-3.0 | linked |
| MapLibre Native and MapLibre Native Qt | BSD-2-Clause | linked, fetched by `scripts/fetch-maplibre.sh` |
| Geist fonts | OFL-1.1 | `app/fonts` |
| Muscle figure, changed from [Écorché](https://github.com/Charleeh/ecorche) | CC-BY-SA-4.0 | `app/figure` |
| Catch2 | BSL-1.0 | tests only |

`app/src/hermes/ui/{anim,scene}`, `app/shaders` and parts of `app/src/hermes/ui/controls` come from [Apollo](https://github.com/caedvx/Apollo), same author, AGPL-3.0-or-later.

The muscle figure is based on BodyParts3D, © The Database Center for Life Science, CC BY 4.0, and Z-Anatomy by Gauthier Kervyn, CC BY-SA 4.0. The parts were joined, smoothed, reshaped and rendered for Hermes; the pictures in `app/figure` stay under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).

Map data comes from [OpenFreeMap](https://openfreemap.org), © OpenMapTiles, data from [OpenStreetMap](https://www.openstreetmap.org/copyright).
