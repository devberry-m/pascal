# Recomp Achievements library

The part that Pascal builds of the [Recomp Achievements SDK](https://github.com/elripalda/RecompAchievements) by Ripalda, unchanged: version 1.2.0, commit `c7bea5445a337c4c394e7c222a2f777258717839` of 2026-12-30. Its tests, samples and bridges for other engines are left out.

It is under its own license, [Recomp Achievements License 1.1](LICENSE), not Pascal's. It includes [rcheevos](sdk/third_party/rcheevos/LICENSE) by RetroAchievements.org and [cJSON](sdk/third_party/cjson/LICENSE), both under the MIT License.

To update it, copy `LICENSE` and, from `sdk/`, `CMakeLists.txt`, `include`, `src` and `third_party` from a newer version, and change the version and commit above. `src/ui/achievements.c` is the only file of Pascal that uses it.
