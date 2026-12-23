<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/icon-dark.png">
  <img src="docs/icon.png" alt="Phoenix Stereo" width="128">
</picture>

# Phoenix Stereo

**صوت ديسكورد بجودة أعلى: ستيريو حقيقي، بتريت حتى 510 kbps، وتحكم كامل في مُرمِّز Opus.**

[![Download](https://img.shields.io/badge/Download-latest%20release-2ea44f?logo=github)](https://github.com/9at00/phoenix-stereo/releases/latest)
![Platform](https://img.shields.io/badge/Windows-10%20%2F%2011-111)
![Language](https://img.shields.io/badge/C%20%2F%20C%2B%2B-Win32%20%2B%20GDI%2B-111)

[تحميل](#التحميل) · [المميزات](#المميزات) · [الاستخدام](#الاستخدام) · [البناء من المصدر](#البناء-من-المصدر) · [English](#english)

</div>

---

## نظرة عامة

Phoenix Stereo تطبيق صغير لويندوز (ملف exe واحد، بدون تثبيت) يعدّل محرك الصوت في ديسكورد (`discord_media_core.dll`) عشان يرسل صوتك بأعلى جودة يدعمها Opus. يكتشف نسخ ديسكورد المثبتة تلقائيًا (Stable و PTB و Canary و Development)، ويحفظ نسخة أصلية من الملف عشان تقدر ترجع لها بضغطة زر.

## المميزات

| | |
|---|---|
| 🎧 **ستيريو حقيقي** | يحوّل مسار الالتقاط والترميز كامل إلى قناتين، أو مونو إذا تبي |
| 📶 **بتريت مخصص** | من 64 إلى 510 kbps مع اختيار CBR أو VBR |
| ⚙️ **تحكم كامل في Opus** | التعقيد، عرض النطاق والحد الأعلى له، نوع الإشارة، وضع التطبيق، عمق البت (LSB)، FEC، نسبة فقد الحزم، وإيقاف التنبؤ |
| 🎙️ **معالجة الصوت** | تشغيل أو إيقاف كل مرحلة لحالها: إلغاء الصدى (AEC)، Krisp، التحكم التلقائي بالصوت (AGC)، وخفض صوت ويندوز (Ducking)، بالإضافة إلى DTX/VAD |
| 🔁 **تطبيق تلقائي** | يعيد التعديل بنفسه بعد كل تحديث لديسكورد |
| ⬆️ **تحديث ذاتي آمن** | يتحقق من الحجم و SHA-256 قبل تثبيت أي إصدار جديد، ويرجع للإصدار السابق إذا فشل شي |
| ↩️ **استعادة بضغطة** | يرجّع الملف الأصلي من النسخة الاحتياطية |
| 🌐 **عربي وإنجليزي** | واجهة كاملة مع دعم RTL وخط Tajawal مضمّن |

## التحميل

حمّل `phoenix-stereo.exe` من **[آخر إصدار](https://github.com/9at00/phoenix-stereo/releases/latest)**.

> [!TIP]
> حط البرنامج في مجلد تقدر تكتب فيه (مثل سطح المكتب أو مجلد المستخدم) عشان يقدر يحدّث نفسه. التحديث ما يشتغل إذا كان في `Program Files`.

## الاستخدام

1. افتح `phoenix-stereo.exe`.
2. اختر نسخ ديسكورد اللي تبي تعدّلها، واضبط الإعدادات من تبويب **أساسي** وتبويب **متقدم**.
3. اضغط **تعديل**، وبعدها أعد تشغيل ديسكورد.
4. للرجوع للوضع الأصلي اضغط **استعادة**.

> [!NOTE]
> إذا غيّرت الإعدادات بعد ما طبّقت التعديل، اضغط **تعديل** مرة ثانية عشان تتفعّل.
> إذا كنت تستخدم إصدار أقدم من 1.0.2، اضغط **استعادة** ثم **تعديل** بعد التحديث، لأن الإعدادات في الإصدارات القديمة ما كانت تتطبق صح.

### سطر الأوامر

```text
phoenix-stereo.exe --status
phoenix-stereo.exe --patch   [--channel stable|ptb|canary|development] [--bitrate 64..510]
                             [--complexity 0..10] [--channels 1|2] [--vbr 0|1] [--fec 0|1] ...
phoenix-stereo.exe --restore [--channel ...]
phoenix-stereo.exe --auto 0|1
```

شغّل البرنامج بدون معاملات صحيحة عشان تشوف القائمة الكاملة.

## كيف يشتغل

- يدوّر على `discord_media_core.dll` داخل مجلدات `phoenix-*` في `%LOCALAPPDATA%\Discord*`.
- يحدد أماكن التعديل عن طريق بصمات بايتات (signatures) بدل العناوين الثابتة، فيشتغل مع تحديثات ديسكورد ما دام الكود الأساسي ما تغيّر.
- يضيف hook صغير قبل `opus_encoder_ctl` يُولَّد من إعداداتك وقت التطبيق، ويتوزّع على الفراغات الفاضية (int3) داخل قسم الكود.
- يحفظ نسخة أصلية باسم `discord_media_core.dll.stock.bak`، ويستبدل الملف بشكل آمن، ويرجع للأصل إذا فشل أي شي.

## البناء من المصدر

**المتطلبات:** Visual Studio 2026 (أو أحدث) مع حزمة *Desktop development with C++*.

```powershell
.\build-msvc.bat
```

الناتج يكون في `dist\phoenix-stereo.exe`. إذا كان Visual Studio مثبت في مسار غير الافتراضي، عدّل المتغير `VS` في `build-msvc.bat`.

### هيكل المشروع

```text
src/
  main.c        نقطة البداية وأوامر سطر الأوامر
  ui.cpp        الواجهة (GDI+، نافذة شفافة، عربي/إنجليزي)
  engine.c      تحليل ملف PE، البحث بالبصمات، وتوليد الـ hook
  install.c     اكتشاف نسخ ديسكورد، النسخ الاحتياطي، والاستبدال
  settings.c    الإعدادات في الريجستري والتطبيق التلقائي
  update.c      التحديث الذاتي عبر GitHub Releases
  version.h     رقم الإصدار (المصدر الوحيد)
release.ps1     يرفع الرقم ويبني وينشر Release
```

## إخلاء مسؤولية

هذا المشروع غير تابع لـ Discord Inc. ولا معتمد منها. تعديل ملفات العميل قد يخالف شروط خدمة ديسكورد، واستخدامه على مسؤوليتك. كل تعديل يمكن التراجع عنه بزر **استعادة**.

---

<a id="english"></a>

<div dir="ltr">

## English

**Phoenix Stereo** is a tiny, portable Windows app that patches Discord's voice engine (`discord_media_core.dll`) for higher quality voice: true stereo, bitrates up to 510 kbps, and full control over the Opus encoder (complexity, bandwidth, signal type, application mode, LSB depth, FEC, packet loss, prediction), plus per-stage toggles for echo cancellation, Krisp, AGC and Windows ducking.

- Detects Stable, PTB, Canary and Development installs automatically.
- Signature-based patching, with a stock backup and one-click restore.
- Optional auto re-patch after Discord updates.
- Safe self-update from GitHub Releases, verified by size and SHA-256.
- Arabic and English UI.

**Download:** grab `phoenix-stereo.exe` from the [latest release](https://github.com/9at00/phoenix-stereo/releases/latest).
**Build:** run `build-msvc.bat` with Visual Studio 2026 (C++ desktop workload) installed.

*Not affiliated with or endorsed by Discord Inc. Modifying the client may violate Discord's Terms of Service; use at your own risk.*

</div>

<div align="center">

<sub>Made by <b>9at</b> · Based on <a href="https://github.com/w8fyz/phoenix-stereo">phoenix-stereo</a> by yvq &amp; fy5</sub>

</div>
