---
id: 123
title: Add GitHub Release updater to AppImage and APK
status: resolved
symptom: Packaged AppImage and APK builds do not check GitHub Releases or offer an in-app update path.
tags: reported,release,appimage,android,updater
created: 2026-08-31
updated: 2026-12-23
---

### Note (2026-08-31)
IMPLEMENTED 2026-08-31: AppImages embed gh-releases-zsync metadata, bundle pinned AppImageUpdate, and emit a nonempty .zsync sidecar; the extracted package and embedded metadata were inspected. Android checks GitHub Releases automatically and manually from Settings, downloads only the version-named release APK, and refuses a wrong package, non-newer versionCode, or mismatched signing certificate before Android's user-confirmed installer. A signed release APK still requires the maintainer keystore and device acceptance.

### Note (2026-12-23)
On Linux the bundled AppImageUpdate is replaced by the shared, signed updater, which Windows and macOS get too (plan 0157). The `.zsync` file is still published for the copies that have the old one. Android keeps the updater described here.
