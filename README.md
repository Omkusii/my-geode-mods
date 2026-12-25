# Omkusii Mod Installer

Мод для Geode (Geometry Dash), который устанавливает моды Omkusii прямо из
GitHub, не выходя из игры.

- **Цель:** Geometry Dash 2.2091, Geode 6.1.0, Android arm64-v8a
  (проверялось под Samsung S25 FE, Android Launcher 1.9.1)
- **ID мода:** `omkaa.installer`
- **Каталог:** корень репозитория <https://github.com/Omkusii/my-geode-mods>

## Как это работает

1. В главном меню, в нижнем ряду кнопок, появляется кнопка с бумажным
   самолётиком и буквой O (`resources/installer-button.png`, 128×128).
   Кнопка добавляется в `bottom-menu` через Node IDs, оригинальные кнопки
   не заменяются, дубликаты не создаются.
2. По нажатию открывается окно установщика. Мод запрашивает список файлов
   корня репозитория через GitHub API, отбирает только `.geode`-файлы
   (`LICENSE`, исходники `.cpp`/`.hpp`, `.zip` и папки игнорируются).
3. Для каждого `.geode` скачивается пакет и читается `mod.json` **внутри
   пакета**: название, версия, описание, автор. Название из имени файла
   не берётся.
4. Перед показом кнопки DOWNLOAD пакет проверяется: валидный `mod.json`,
   поддерживаемая версия Geode, версия GD для Android совпадает с текущей
   (или `*`), внутри есть бинарник `<id>.android64.so`. Неподходящие
   пакеты показываются с причиной и кнопкой BLOCKED.
5. DOWNLOAD устанавливает пакет в папку модов Geode
   (`geode::dirs::getModsDir()`, на Android это
   `Android/media/com.geode.launcher/game/geode/mods/`):
   - пакет сначала пишется во временный файл и повторно проверяется;
   - если мод с таким id уже стоит (под любым именем файла), заменяется
     именно он, а старая версия сохраняется рядом как `<файл>.geode.bak`;
   - чужие и повреждённые файлы не перезаписываются;
   - если в каталоге версия новее установленной, кнопка называется UPDATE,
     если та же или старше — INSTALLED.
6. После успешной установки появляется кнопка RESTART. Она перезапускает
   игру штатным `geode::utils::game::restart()`; если Android не даст
   перезапуститься автоматически, закрой игру и открой вручную — мод
   подхватится при запуске.

Ошибки сети, лимит GitHub API (60 запросов/час без токена) и повреждённые
пакеты показываются текстом в окне, игра при этом не падает.

## Как добавить мод в каталог

Положи готовый `.geode` (с бинарником под android64, GD 2.2091, Geode 6.x)
в **корень** репозитория `Omkusii/my-geode-mods` и запушь. Установщик
подхватит его сам при следующем открытии. Файлы в подпапках и в GitHub
Releases установщик не смотрит.

## Установка готового .geode

Скопируй `omkaa.installer.geode` в
`/storage/emulated/0/Android/media/com.geode.launcher/game/geode/mods/`
(или установи через Geode Launcher: Install from file) и перезапусти игру.
Зависимость `geode.node-ids` Geode подтянет сам.

## Сборка

### Вариант 1: GitHub Actions (рекомендуется)

В проекте лежит `.github/workflows/build.yml`. Он запускается сам при пуше
исходников (или вручную: **Actions → Build Omkusii Mod Installer → Run
workflow**), генерирует текстуры, собирает `.geode` под Android64, кладёт
его в артефакты запуска и коммитит готовый `omkaa.installer.geode` в корень
репозитория — туда, откуда его читает каталог установщика. Ничего ставить
на телефон не надо.

### Вариант 2: Termux на телефоне

Честно: официальный Android NDK собирается только под x86_64-хост, поэтому
прямо в Termux сборка не заведётся. Рабочий путь — Linux arm64 внутри
Termux через proot-distro плюс arm64-сборка NDK. Это дольше и капризнее
GitHub Actions, но возможно:

```sh
# В Termux:
pkg update && pkg install proot-distro git
proot-distro install ubuntu
proot-distro login ubuntu

# Дальше внутри Ubuntu:
apt update
apt install -y git cmake ninja-build clang python3 rustc cargo unzip curl
```

Geode CLI (есть официальная linux-arm сборка):

```sh
# Актуальную версию смотри на https://github.com/geode-sdk/cli/releases
CLI_VERSION=v4.0.2
curl -L -o /tmp/geode-cli.zip \
  "https://github.com/geode-sdk/cli/releases/download/${CLI_VERSION}/geode-cli-${CLI_VERSION}-linux-arm.zip"
unzip /tmp/geode-cli.zip -d /usr/local/bin
geode --version
```

Geode SDK 6.1.0 и бинарники под Android:

```sh
git clone --branch v6.1.0 --depth 1 https://github.com/geode-sdk/geode.git ~/geode-sdk
geode sdk install ~/geode-sdk
export GEODE_SDK=~/geode-sdk
geode sdk install-binaries -p android64
```

Android NDK под arm64-хост (официальной сборки Google нет, используется
сообществная сборка termux-ndk; проверяй источник и контрольные суммы):

```sh
# https://github.com/lzhiyong/termux-ndk — релиз под linux aarch64
# Распакуй NDK, например, в ~/android-ndk, затем:
export ANDROID_NDK_ROOT=~/android-ndk
```

Сборка мода:

```sh
git clone https://github.com/Omkusii/my-geode-mods.git
cd my-geode-mods
python3 tools/make_textures.py   # если logo.png и текстуры кнопки ещё нет
geode build -p android64
# Готовый пакет: build-android64/omkaa.installer.geode
cp build-android64/omkaa.installer.geode \
  /storage/emulated/0/Android/media/com.geode.launcher/game/geode/mods/
```

Если CLI или NDK на телефоне не заведутся — это ограничение хост-бинарников,
а не проекта; тогда собирай через GitHub Actions (вариант 1) или на ПК с
Linux/Windows по официальной инструкции Geode:
<https://docs.geode-sdk.org/getting-started/create-mod/>

### Вариант 3: ПК (Linux/Windows/macOS)

Поставь Geode CLI, затем:

```sh
geode sdk install            # SDK, версия из mod.json — 6.1.0
geode sdk install-binaries -p android64
# Android NDK: скачай с developer.android.com и укажи путь
export ANDROID_NDK_ROOT=/path/to/android-ndk
geode build -p android64
```

## Структура проекта

```
mod.json                        метаданные мода (Geode 6.1.0, GD 2.2091 android)
CMakeLists.txt                  стандартная сборка Geode-мода
src/main.cpp                    кнопка в главном меню (хук MenuLayer)
src/InstallerPopup.hpp/.cpp     окно каталога, GitHub API, проверка и установка
resources/installer-button.png  текстура кнопки, 128×128
logo.png                        логотип мода, 336×336
tools/make_textures.py          генератор текстур (Python + Pillow)
about.md / changelog.md         описание для Geode
.github/workflows/build.yml     сборка Android64 в GitHub Actions
```

Текстуры перегенерируются так: `python3 tools/make_textures.py`
(нужен Pillow и шрифт Noto Sans Black).

## Лицензия

MIT, как и репозиторий каталога.
