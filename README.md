# bmw-cic-mmi: Android Auto and CarPlay for the BMW CIC head unit

Two plugins for the BMW CIC HIGH head unit, each installed by its own USB stick or both from one stick with an
on-screen menu, and the libraries they share.
Each plugin's README says how to build it.

> [!IMPORTANT]
> **Before opening an issue, read the [FAQ](FAQ.md).**

## Что изменено в этом форке

Форк [wdijahah/bmw-cic-mmi](https://github.com/wdijahah/bmw-cic-mmi) для BMW E60 с CIC High (HmiMain `B1107-501-1121A`)
и проекцией на стекло. Основа - ветка `milestone` авторов на 27.12.2026 (`b83b758`, Pre Release 3 и новее). Изменения
касаются только CarPlay.

*This fork adds CarPlay's turns on the E60's head-up display and a long press for MENU; the documentation below is
upstream's, in English, with the new settings added.*

**Добавлено**

- **Навигация CarPlay на проекции (HUD) E60:** стрелка, расстояние, название улицы и полоса перед поворотом. Данные
  присылает iPhone, проверено с Яндекс Навигатором. Штатная навигация BMW главнее. По умолчанию выключено, как
  включить: [cpl/README.md](cpl/README.md#turns-on-the-head-up-display-e60).
- **Долгое нажатие MENU:** коротко - домашний экран CarPlay, дольше 0,7 с - главное меню CIC (`menu_hold` в
  [`buttons.txt`](cpl/README.md#button-remapping-cplsetbuttonstxt)).
- **Звук по Wi-Fi:** после сбоя звукового процессора следующая сессия начинается чисто, поэтому сбои не идут сериями.
  Сами пропажи звука на паузах и смене треков исправлены у авторов.
- **Сборка под Windows** инструментами QNX 6.3.0 SP3, с одинаковым результатом при каждой сборке.
- **Страница диагностики** ([`diag/`](diag/README.md)): отдельный плагин, только чтение ошибок. Работа остановлена: на E60
  из CIC читаются только блоки шины K-CAN, а двигатель, коробка и DSC не отвечают. В CarPlay и на его флешку не входит.

**Взято из ещё не принятых предложений авторам** (автор frvnzz):

- [#347](https://github.com/wdijahah/bmw-cic-mmi/pull/347): если телефон ушёл, через 25 секунд вместо застывшей картинки
  открывается страница CarPlay;
- [#334](https://github.com/wdijahah/bmw-cic-mmi/pull/334) и [#276](https://github.com/wdijahah/bmw-cic-mmi/pull/276):
  картинка возвращается после быстрого выхода из CarPlay и после зависания видеопроцессора.

**Что проверено в машине на 27.12.2026:** HUD, долгое MENU и звук - в прежней сборке, на основе Pre Release 2. Нынешний
код на основе Pre Release 3, предложения #276, #334, #347 и исправление подсказки, которая могла не появиться на HUD в
начале маршрута, проверены только на компьютере.

С вопросами по этим изменениям не обращайтесь к авторам оригинала: они к ним не относятся.

## Что где лежит

| Path                                  | What                                                    |
| ------------------------------------- | ------------------------------------------------------- |
| [`aa/`](aa/README.md)                 | AAPlugin: Android Auto                                  |
| [`cpl/`](cpl/README.md)               | CPPlugin: Apple CarPlay                                 |
| [`com/c64avc/`](com/c64avc/README.md) | H.264 High-profile decoder blob for the CIC's DM642 DSP |
| `com/wireless/realtek/`               | Realtek's RTL8821CU Wi-Fi and Bluetooth firmware        |
| [`com/instmenu/`](com/instmenu/README.md) | One stick for both plugins, chosen with the iDrive knob |
| [`diag/`](diag/README.md)             | DGPlugin: fault memories of the K-CAN units (this fork, stopped) |

Clone with `--recurse-submodules` (or run `git submodule update --init --recursive` after a plain clone).

## Required CIC coding

Code the CIC, then the Combox or MULF2 if the car has one (e.g. with NCS Expert on E-series or E-Sys on F-series), and
restart the CIC:

| Component             | Field           | Set to                                                                 |
| --------------------- | --------------- | ---------------------------------------------------------------------- |
| CIC (`CIC`/`HU_CIC`)  | `REMOTE_HMI`    | `aktiv`                                                                |
| CIC                   | `SVS`           | `aktiv`                                                                |
| CIC                   | `MIC_OVER_MOST` | `aktiv` (`nicht_aktiv` if the microphone is wired directly to the CIC) |
| Combox                | `BT_EIN_AUS`    | `aktiv`                                                                |
| MULF2 High, no TCU    | `MIC_SOURCE`    | `mic_from_wire` (not confirmed on a car yet)                           |
| MULF2 High with a TCU | `MIC_SOURCE`    | `mic_from_most_or_no_mic` (not confirmed on a car yet)                 |
| MULF2 basic           | nothing to code |                                                                        |
| TCU                   | nothing to code |                                                                        |

Without `REMOTE_HMI` the plugins do not appear in Multimedia. The other fields are for voice/call audio and the
microphone: [Troubleshoot CarPlay](cpl/README.md#troubleshooting).

Licences are per directory: `aa/LICENSE.md`, `cpl/LICENSE`, `com/c64avc/LICENSE`, `com/instmenu/LICENSE.md`,
`com/wireless/realtek/LICENCE.rtlwifi-firmware.txt`; `NOTICE` lists the third-party components.
