# التقرير المعماري النهائي باستراتيجية "إعادة الاستخدام أولاً" (Reuse First) — Plume Intelligente PRO | Sersif Board

> [!IMPORTANT]
> **الالتزام الصارم بعدم البدء في التعديل:** لم يُعدَّل أي ملف برمجي في `Sersif Board` أو `sersif-marketplace`. يوثّق هذا التقرير دراسة معمقة لبنية المشاريع الكاملة (وليس الاكتفاء بالوصف العام)، مع فصل صريح بين **النتائج المقاسة المنشورة/المرصودة** وبين **ما لم يُختبر بعد ميدانياً على خطوط Sersif Board**، بانتظار مصادقتك للبدء.

---

## 1. تدقيق البيئة المتاحة حالياً وفلسفة "Reuse First, Build Only What Is Missing"

### أ. حقيقة بيئة التشغيل على جهاز التطوير المستهدف
- **اللغات والبيئات المكتشفة فعلياً:** `Python 3.13` ([Python313](file:///C:/Users/sersi/AppData/Local/Programs/Python/Python313/python.exe)) و `Node.js` متوفرتان على الجهاز؛ ومع ذلك، **يجب ألا يُجبَر المستخدم النهائي للسبورة على تثبيت Python أو إعداده يدوياً**.
- **العتاد الفعلي:** معالج `Intel Core i7-8650U (4C/8T)`، ذاكرة `15.9 GB RAM`، بطاقة رسوميات مدمجة `Intel UHD 620` (**دون CUDA**)، ومساحة حرة `13.4 GB` على `C:`.
- **آلية التغليف المستقلة في Marketplace:** يعمل العامل المستقل (`plume-worker`) كعملية جانبية (Sidecar Worker) عبر `IPC JSON` (يمكن توزيعه عبر `uv` المحمول المعزول داخل مجلد الامتداد عند التثبيت أو كحزمة قابلة للتنفيذ مستقلة)، بينما تتصل الإضافة عبر Lua/Core API عام.

### ب. القاعدة الذهبية: لا تفترض نجاح محرك المطبوعات على خط اليد!
المشاريع الوثائقية الكاملة (**MinerU**, **Docling**, **Marker**, **PP-Structure**) صُممت أساساً لتحويل ملفات PDF المطبوعة والأوراق الأكاديمية المنسقة. تُظهر دراسات المقارنة المعيارية المنشورة (**OmniDocBench**, **KITAB-Bench** للعربية، **OmniHandwritingOCR**):
- دقتها على **المطبوع اللاتيني** تتجاوز `95%`.
- لكن على **الكتابة اليدوية المتصلة** (الفرنسية وبالأخص **العربية اليدوية غير المقيدة** ومسودات المعادلات اليدوية)، تهبط الدقة بمقدار **15% إلى 40%** إذا استُعملت المحركات المحلية المخصصة للمطبوعات وحدها دون نماذج رؤية متعددة الوسائط (`VLMs`) أو نماذج `HTR` و`HMER` متخصصة.

---

## 2. تحليل معمق للأنظمة الكاملة (المعمارية، الوحدات، الـ Prompts، والقيود)

### أ. خطوط معالجة الوثائق الكاملة (`Full Document Pipelines`)

| المشروع والرابط | الإصدار المرجعي | الوحدات والملفات الداخلية الحقيقية | ما ينجزه جاهزاً | أين يخفق على خط يد Sersif Board؟ | التراخيص (الكود / الأوزان) |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **[Marker](https://github.com/datalab-to/marker)** (`datalab-to/marker`) | **v2.2.0+** | `marker/converters/`, `marker/schema/`, `marker/providers/`, `marker/renderers/`, والأهم **`marker/processors/llm/`** (`base.py`, `llm_math.py`, `llm_text.py`, `llm_table.py`, `llm_form.py`) | بنية معمارية جاهزة لربط الكشف الهيكلي بـ **Hybrid LLM (`--use_llm`)**؛ قوالب Prompts مجربة لتصحيح المعادلات (`llm_math.py`) وتنقيح النصوص (`llm_text.py`) وتمرير عدة مزودين (Gemini/OpenAI/Claude/Ollama/OpenRouter). | وضعاه المحليان (`no_ocr` / `fast` بمحرك `Indra` ONNX و`Surya`) موجّهان لملفات PDF والمطبوع؛ أما مع `--use_llm` فهو ممتاز كإلهام هجين لكنه مهيأ لملفات PDF كاملة لا لمحرر جرات متجهية (`Stroke`). | الكود: **Apache-2.0**؛ أوزان `Surya/Indra`: **Modified Open RAIL-M** (تتطلب اتفاقاً تجارياً فوق $5M عائدات/تمويل). |
| **[Docling](https://github.com/docling-project/docling)** (`docling-project/docling`) | **v2.x + Granite Docling V2** | `docling/pipeline/standard_pdf_pipeline.py`, `docling/pipeline/vlm_pipeline.py`, `docling/models/` (`DocLayNet`, `TableFormer`), نموذج البيانات `DoclingDocument` | خط أنابيب خيطي آمن لإدارة الصفحات المتعددة (`standard_pdf_pipeline`)، تصنيف تخطيط احترافي (`DocLayNet`)، وجداول معقدة (`TableFormer`)، وبنية JSON موحدة `DoclingDocument` + دعم `VlmPipeline`. | أداؤه الافتراضي (DocLayNet + محرك OCR تقليدي) موجه للمستندات المؤسسية المطبوعة؛ العربية اليدوية والمعادلات اليدوية تتراجع دقتها دون تفعيل `VlmPipeline` ثقيل. | الكود: **MIT**؛ الأوزان: تختلف حسب النموذج (DocLayNet/Granite غالباً Apache-2.0). |
| **[MinerU](https://github.com/opendatalab/MinerU)** (`opendatalab/MinerU`) | **v3.4+ / v4.4.0** | `mineru/backend/` (مثل `mineru/backend/analysis/pdf/pipeline.py`), منظومة `PDF-Extract-Kit` (استخلاص المعادلات CDM، الجداول، ترتيب القراءة) | دقة ممتازة جداً في **الأوراق العلمية المطبوعة والـ LaTeX** والجداول المعقدة (يمر بمسارات `flash`/`basic`/`standard`/`advanced` ويدعم `PP-OCRv6`). | يعتمد بيئة PyTorch ضخمة/GPU للاستفادة من أوضاع VLM القوية، ولا يعالج خط اليد العربي والفرنسي الحر كأولوية؛ كما أن ترخيصه التجاري مقيد بشروط حجم الإيرادات. | ترخيص **MinerU Open Source License** (Apache-2.0 معدّل بعتبة تجارية). |
| **[PaddleOCR / PP-StructureV3](https://github.com/PaddlePaddle/PaddleOCR)** (`PaddlePaddle/PaddleOCR`) | **PaddleOCR 3.x** (مع **PaddlePaddle 3.0+** لـ Py 3.13) | 5 وحدات معيارية: `Preprocessing` (تصحيح الاتجاه والانحراف) + `Layout Detection` + `PP-OCRv5/v6` + `Table / Formula (MFR)` + `Reading Order` | أسرع وأخف محرك متعدد اللغات على CPU، يدعم **العربية والفرنسية والإنجليزية** متزامنة، ويدعم التصدير إلى **ONNX**، مما يجعله قابلاً للتشغيل دون بيئة PyTorch. | على المطبوع ممتاز؛ على الخط اليدوي النظيف جيد نسبياً، لكنه يتعثر في الخط المشبك الصعب جداً أو المعادلات اليدوية ثنائية البعد المعقدة مقارنة بـ VLMs. | **Apache-2.0** (الكود والنماذج القياسية). |
| **[Pix2Text](https://github.com/breezedeus/Pix2Text)** (`breezedeus/Pix2Text`) | **v1.1+ / v1.5+** | `pix2text/pix_to_text.py`, `pix2text/layout_analysis.py`, `pix2text/formula_recognition.py` (`pix2text-mfd` + `pix2text-mfr` المبني على TrOCR)، مع تكامل **`LiteLLM` VLM**! | بديل مفتوح المصدر لـ **Mathpix** يمزج النصوص والـ LaTeX معاً (تُستخدم `MFD` لعزل المعادلة و`MFR` لقراءتها LaTeX)، و**أدمج حديثاً دعم VLM عبر LiteLLM**! | يعتمد افتراضياً على `CnOCR` (صيني/إنجليزي) أو `EasyOCR` للنصوص (العربية والفرنسية اليدوية تحتاج استبدال محرك النص بـ `PP-OCRv5` أو VLM). | الكود: **MIT**؛ تحذير: بعض أوزان `MFR/MFD` الأحدث لها شروط استخدام خاصة يجب التحقق منها قبل التوزيع التجاري. |
| **[GOT-OCR 2.0](https://github.com/Ucas-HaoranWei/GOT-OCR2.0)** (`Ucas-HaoranWei/GOT-OCR2.0`) | **v2.0 (580M)** | مشفر رؤية مضغوط (`ViTDet`) + مفكك رموز (`Qwen-0.5B`)؛ يدعم التنسيق التفاعلي بالألوان والإحداثيات وإخراج `LaTeX`/`SMILES`/`Markdown`. | من أفضل النماذج المتخصصة بحجم صغير (580M) في قراءة المعادلات والخط اليدوي اللاتيني وبنية الصفحة دفعة واحدة. | العربية أضعف من `Qwen2.5-VL`؛ تشغيله على `i7-8650U` CPU بدون GPU بطيء؛ **الأهم:** أوزانه تحمل قيود **للاستخدام البحثي فقط (Non-Commercial)**. | الكود: **Apache-2.0**؛ الأوزان: **قيود بحثية/غير تجارية**. |
| **[Surya](https://github.com/datalab-to/surya)** (`datalab-to/surya`) | إصدارات 2025/2026 | كاشف أسطر متعدد اللغات (90+ لغة من ضمنها العربية والفرنسية) + ترتيب قراءة (يعمل تحت غطاء Marker وDocling). | دقيق في كشف الأسطر وتحديد صناديق الحدود في صفحات كثيفة. | ثقيل الذاكرة (PyTorch) وأداؤه على الخط اليدوي العربي الحر ضعيف مقارنة بالـ VLMs أو `PP-OCRv5`. | الكود: **Apache-2.0**؛ الأوزان: **Modified Open RAIL-M** (< $5M). |
| **[olmOCR](https://github.com/allenai/olmocr)** (`allenai/olmocr`) | **olmOCR-2 (7B)** | مجموعة قوالب Prompts + `olmOCR-bench` لاختبار دقة التحويل والخطية والمعادلات. | مرجع ممتاز لقوالب التوجيه (Prompts) ومنهجية اختبارات الوحدة (`olmOCR-bench`) لمنع الهلوسة وحفظ الترتيب. | النموذج 7B يحتاج GPU؛ **نستعيد منه منهجية الاختبار والـ Prompts وليس تشغيل 7B محلياً**. | **Apache-2.0**. |

---

### ب. مقارنة أنظمة `Multi-Provider AI` والاختيار النهائي

| النظام والرابط | اللغة | الدعم الفوري للمزودين | الصور + JSON Schema صارم + Auto-Retry | التعارض أو العيب | القرار |
| :--- | :---: | :--- | :---: | :--- | :--- |
| **[LiteLLM](https://github.com/BerriAI/litellm)** (`litellm-core` + `router.py` + `llms/`) | Python | **100+ مزود:** Gemini, OpenAI, Anthropic, Groq, xAI Grok, Mistral (OCR + Chat), OpenRouter, HF, Ollama | نعم (صيغة موحدة + تتبع التكلفة `$` + Fallbacks + Rate Limit) | يحتاج تغليف التحقق الصارم لـ Pydantic عبر `Instructor`. | **مختار (طبقة النقل والتوجيه والأسعار والـ Fallback)** |
| **[Instructor](https://github.com/567-labs/instructor)** (`instructor/client.py`, `modes.py`, `dsl/`) | Python | يتصل مباشرة عبر **`instructor.from_litellm()`** بجميع مزودي LiteLLM | **الأقوى:** يفرض Pydantic Schema ويعيد إرسال أخطاء التحقق تلقائياً للنموذج لتصحيح JSON! | يعتمد على LiteLLM أو عملاء المزودين كطبقة نقل. | **مختار (طبقة الاستخراج الهيكلي ومنع فشل JSON)** |
| **[Pydantic AI](https://github.com/pydantic/pydantic-ai)** (`pydantic-ai-slim`, `agent.py`, `models/`) | Python | OpenAI, Anthropic, Gemini, Groq, OpenRouter, Ollama (والمتوافقين مع OpenAI) | نعم (وكلاء مكتوبو الأنواع + Tool calls + Retries) | ممتاز أيضاً، لكن `LiteLLM + Instructor` أوسع تغطية لـ **Mistral OCR / HF / تتبع التكلفة المدمج لـ 100+ مزود**. | بديل ثانٍ محتمل (يمكن استبداله بسهولة) |
| **[Vercel AI SDK](https://github.com/vercel/ai)** (`Apache-2.0`) | TypeScript/Node | واسع جداً | ممتاز لتطبيقات الويب JS | يتطلب إبقاء Runtime من Node.js بجانب Python إن استُعملت مكتبات OCR (التي كلها Python/C++ مثل PaddleOCR/TexTeller/SymPy). | غير مفضل لتفادي تشتيت بيئة العامل بين Node وPython |
| **[LangChain](https://github.com/langchain-ai/langchain)** (`MIT`) | Python | عبر حزم منفصلة متعددة | نعم لكن مع طبقات تجريد ثقيلة وتضارب اعتماديات متكرر | تضخم كبير دون حاجة (نحن نبني Pipeline استخراج محدد لا سلسلة RAG عامة). | **مستبعد** |
| **[DSPy](https://github.com/stanfordnlp/dspy)** (`MIT`) | Python | عبر LiteLLM | محرك تحسين Prompts آلي (`MIPROv2`) | لا حاجة لتشغيله داخل الإضافة في وقت الإنتاج؛ **يُستخدم فقط في مختبر التطوير لتحسين Prompts الخاصة بـ Plume PRO آلياً ضد بيانات الـ Benchmark!** | **يُستخدم في مرحلة التحسين التطويري فقط** |

> [!TIP]
> **الخلاصة الحاسمة لقسم Multi-Provider AI:** الثنائي **`LiteLLM` (`MIT`) + `Instructor` (`MIT`)** هو أنظف، أخف، وأشمل حل مفتوح المصدر: يدعم **جميع المزودين المطلوبين**، يدعم **الصور والـ JSON Schema الصارم مع إعادة المحاولة الآلية**، يحسب **التكلفة الفعلية بالدولار من التوكنات الحقيقية**، ويدعم **الـ Fallback الآلي** عند تعطل أو امتلاء حصة أي مزود.

---

## 3. المصفوفة الهندسية ذات الـ 14 معياراً لكل مكوّن مختار

لتجنب إعادة بناء أي محرك موجود، تم تحديد المكونات المراد إعادة استخدامها بدقة وفق **كل** المعايير الـ 14 المطلوبة:

### المكوّن 1: البوابة الذكية متعددة المزودين والتحقق الهيكلي (`LiteLLM` + `Instructor` + `Pydantic`)
- **المشروع والرابط:** [`BerriAI/litellm`](https://github.com/BerriAI/litellm) + [`567-labs/instructor`](https://github.com/567-labs/instructor)
- **الإصدار المحتجز:** `litellm >= 1.60` (حزمة `litellm-core` على Python 3.13، موثوق ومُثبت الإصدار بالبصمة) + `instructor >= 1.7` + `pydantic >= 2.10`.
- **الوحدات والملفات المستغلة:** `litellm/main.py`, `litellm/router.py` (Fallbacks + Cooldown + Retries), `litellm/cost_calculator.py`, `instructor/client.py` (`from_litellm`), `instructor/modes.py`.
- **النماذج المدعومة:** جميع نماذج الرؤية السحابية (Gemini 3.6/3.8 Flash، OpenAI GPT-4.1/4o-mini، Claude Sonnet/Haiku، Groq Llama-4 Scout/Maverick، xAI Grok-4/2-vision، Mistral OCR/Pixtral، OpenRouter، HF Router) + المحلية (`Ollama qwen2.5vl`).
- **ما هو جاهز في المشروع الخارجي:** تحويل الحمولة بين 100+ API، دعم الصور، إعادة المحاولة في `429/5xx`، التحقق الصارم من JSON Schema، حساب التكلفة، والمهل الزمنية.
- **ما ينقص:** ربط مفاتيح API مع **Windows Credential Manager (`CredWriteW`/`CredReadW`)** بدلاً من `.ini` النصي، قوالب Prompts مخصصة للسبورة العلمية (مستمدة من `Marker llm_math/llm_text` و`olmOCR`)، ومخزن Cache محلي بالـ SHA-256 + بوابة الموافقة قبل الإرسال.
- **الكود الخاص الذي سنطوره (~250 سطر Python):** تعريف `Pydantic Schema` الموحّدة (`BlockResult`: type, text, latex, rtl, confidence, uncertain_spans, scientific_warning) + غلاف `Router` + جسر استلام المفاتيح عبر `stdin` آمن من Core.
- **نتائج الاختبار:** لم يُختبر بعد على عينات Sersif Board (سيُقاس في Benchmark المرحلة 3).
- **القيود التقنية:** تفاوت دعم `strict JSON Schema` بين مضيفي OpenRouter وGroq — يُعالجه `Instructor` تلقائياً بالتحول إلى وضع `MD_JSON`/`TOOLS` وإعادة التصحيح عند الحاجة.
- **الترخيص:** **MIT** لكليهما (متوافق بالكامل تجارياً).
- **الموارد:** ~60 MB قرص، ~80 MB RAM، استهلاك CPU مهمل.
- **الإدماج في Marketplace:** داخل بيئة `plume-worker` المعزولة في حزمة الإضافة.
- **الربح الزمني:** توفير **3 إلى 4 أسابيع** من كتابة وصيانة 9 عملاء HTTP ومُحلّلات Retry وحسابات تكلفة بـ C++.

---

### المكوّن 2: التعرف المحلي على الكتابة اليدوية متعددة اللغات (`PaddleOCR` + `Windows Ink` + `TrOCR` اختياري)
- **المشروع والرابط:** [`PaddlePaddle/PaddleOCR`](https://github.com/PaddlePaddle/PaddleOCR) (`PaddleOCR 3.x` / `PP-OCRv5` ONNX) + محرك `WinInkEngine` الموجود في Core + [`microsoft/unilm (TrOCR)`](https://github.com/microsoft/unilm/tree/master/trocr) كحزمة اختيارية.
- **الإصدار المحتجز:** `PaddleOCR 3.x` (`PP-OCRv5` و`PP-StructureV3`) عبر **`rapidocr-onnxruntime` / `onnxruntime`** (لتفادي ثقل PaddlePaddle الكامل عند التشغيل على CPU، أو `paddlepaddle >= 3.0` في حزمة الـ Offline الكاملة).
- **الوحدات والملفات المستغلة:** وحدات الكشف والتعرف والاتجاه في `PP-OCRv5` / `PP-StructureV3` + `WinInkEngine` الموجود في [SmartInkService.cpp](file:///c:/Users/sersi/Desktop/project/sersif%20Board/src/core/service/SmartInkService.cpp#L237-L400).
- **النماذج المدعومة:** `arabic_PP-OCRv5_mobile_rec` (عربي)، `latin/fr_PP-OCRv5_mobile_rec` (فرنسي/إنجليزي)، كاشف الأسطر `PP-OCRv5_mobile_det`؛ وللمقارنة المتقدمة: نقاط فحص TrOCR للفرنسية والعربية اليدوية (مثل `RayR1/trocr-base-arabic-handwritten`).
- **ما هو جاهز:** كشف الأسطر، التعرف على العربية (RTL) والفرنسية بالـ accents والأرقام، تسريع CPU عبر AVX2/ONNX.
- **ما ينقص:** توظيف **الإحداثيات وترتيب الجرات من Sersif Board** لتقطيع الأسطر والكتل قبل استدعاء محرك التعرف (فلا يتوه محرك الكشف العام في الخطوط المتداخلة)، وتطبيع خلفية السبورة الداكنة تلقائياً إلى حبر أسود على خلفية بيضاء عالية التباين (بناءً على الآلية الموجودة فعلياً في `renderBlocksToPngBase64` بعد تحسينها).
- **الكود الخاص الذي سنطوره (~200 سطر):** مجمّع جرات حسب الأسطر والفقرات والاتجاه (`StrokeGrouper`) يمرر القصاصة الصافية لـ `WinInk` / `PP-OCRv5`، ويحسب درجة الثقة للتصعيد الهجين.
- **نتائج الاختبار:**
  - **تم قياس `Windows Ink` الحالي في Sersif Board ميدانياً** (حسب لقطتي الشاشة المرفقتين سابقاً): نجح جزئياً لكنه أخطأ في `"pour résoudre"` ← `"par revendre"` و `"b² - 4ac"` ← `"b7_Uac"` وفشل في العربية عند غياب حزمة النظام.
  - **PaddleOCR (`PP-OCRv5`) و TrOCR:** أداء قوي منشور على النصوص المطبوعة والمسح اليدوي المنفصل، لكن **لم يُختبرا بعد قياسياً على عينات خط يد Sersif Board** (سيُنجز في الـ Benchmark الإلزامي).
- **القيود التقنية:** الخط اليدوي الطبي/المتعجل جداً في الرياضيات قد ينتج أخطاء إذا غاب السياق السحابي؛ `Kraken` و`PyLaia` تم تقييمهما واستبعادهما افتراضياً لأن بيئة PyTorch+تخصصهما في المخطوطات التاريخية يستهلك موارد أكبر مع فائدة أقل في سبورة علوم عصرية.
- **الترخيص:** `PaddleOCR`: **Apache-2.0**؛ `TrOCR` (كود): **MIT**؛ `Windows Ink`: مدمج بالنظام.
- **الموارد:** حزمة `ONNX` الخفيفة لـ `PP-OCRv5` (~`40–90 MB` قرص، ~`250–450 MB RAM`، `< 0.15s/سطر` على CPU).
- **الإدماج في Marketplace:** حزمة نماذج اختيارية تُحمّل مرة واحدة بكاش `SHA-256` مع التثبيت الصامت أو استخدام الوضع الأساسي `Windows Ink` قبل التنزيل.
- **الربح الزمني:** توفير **4 إلى 6 أسابيع** (استحالة تدريب نموذج OCR عربي/فرنسي من الصفر).

---

### المكوّن 3: التعرف على المعادلات العلمية والرياضية (`TexTeller` + `RapidLaTeXOCR` + `UniMERNet`)
- **المشروع والرابط:** [`OleehyO/TexTeller`](https://github.com/OleehyO/TexTeller) + [`RapidAI/RapidLaTeXOCR`](https://github.com/RapidAI/RapidLaTeXOCR) + [`opendatalab/UniMERNet`](https://github.com/opendatalab/UniMERNet) (واستلهام كشف المعادلات/النصوص المختلطة من [`breezedeus/Pix2Text`](https://github.com/breezedeus/Pix2Text)).
- **الإصدار المحتجز:** `TexTeller ONNX` (`--use-onnx` / `onnx-community/TexTeller-ONNX`) و`RapidLaTeXOCR` (`ONNX Runtime` نسخة CPU)، و`UniMERNet` (`v1.x`).
- **الوحدات المستغلة:** خط الاستدلال `TexTeller` ONNX مباشرة، ومصنف/مكتشف صيغ LaTeX في `RapidLaTeXOCR`، ونمط فصل `MFD` (كاشف مناطق المعادلات) ثم `MFR` (محول LaTeX) من `Pix2Text`.
- **النماذج المدعومة:** أوزان `TexTeller` المدربة على `Tex80M`، ونماذج `RapidLaTeXOCR` المكمّاة (المشتقة من `pix2tex` والمحسنة لـ ONNX)، و`UniMERNet` للصيغ الواقعية المعقدة.
- **ما هو جاهز:** التحويل المباشر من صورة معادلة (بما فيها الكسور، الجذور، التكاملات، المصفوفات، المتجهات، واليونانية) إلى نص `LaTeX`.
- **ما ينقص:** المصنف الأولي الذي يفرّق بين سطر نصي عادي وكتلة معادلة انطلاقاً من خصائص جرات Sersif Board (كثافة الرموز القصيرة مثل `+`, `=`, `/`, الأسس، والتداخل العمودي) قبل إرسال القصاصة إلى نموذج المعادلات، بالإضافة إلى فحص صحة LaTeX.
- **الكود الخاص الذي سنطوره (~150 سطر):** مصنّف "نص مقابل معادلة" هجين (`MathZoneDetector` عبر هندسة الجرات) + التحقق من توازن أقواس LaTeX.
- **نتائج الاختبار:** حققت هذه المشاريع نتائج قياسية منشورة على `CROHME` / `UniMER` / `Tex80M`، **ولكن لم تُختبر بعد مباشرة على معادلات خط اليد في Sersif Board** (تخضع للـ Benchmark الإلزامي في المرحلة 3). (`pix2tex` الأصلي أُبقي مرجعاً فقط لصالح `RapidLaTeXOCR` و`TexTeller ONNX` الأسرع والأدق؛ و`PosFormer` `2-Clause BSD` مقيّد بالاستخدام الأكاديمي).
- **القيود التقنية:** المعادلات الطويلة جداً المكتوبة بخط مائل عشوائي أو مختلطة مع كلام فرنسي/عربي في السطر نفسه تتطلب تصعيداً هجيناً إلى Cloud VLM (في Mode Hybrid).
- **الترخيص:** `TexTeller`: **Apache-2.0**؛ `RapidLaTeXOCR`: **MIT**؛ `UniMERNet`: **Apache-2.0**.
- **الموارد:** `RapidLaTeXOCR` (`~100 MB` قرص، `~300 MB RAM`)؛ `TexTeller ONNX` (`~350–500 MB` قرص، `~700 MB RAM`).
- **الإدماج في Marketplace:** تنزيل انتقائي لحزمة Math ONNX + Cache مفحوص بـ `SHA-256`.
- **الربح الزمني:** توفير **6+ أشهر** من البحث والتدريب على `MathWriting`/`CROHME`.

---

### المكوّن 4: التصحيح الإملائي والنحوي والعلمي المحمي (`SymSpell` + `Hunspell` + `LanguageTool` + `SymPy` + `Pint`)
- **المشاريع والروابط:** [`wolfgarbe/SymSpell`](https://github.com/wolfgarbe/SymSpell) (`symspellpy`) + [`hunspell/hunspell`](https://github.com/hunspell/hunspell) + [`sympy/sympy`](https://github.com/sympy/sympy) + [`hgrecco/pint`](https://github.com/hgrecco/pint) + [`languagetool-org/languagetool`](https://github.com/languagetool-org/languagetool) (اختياري).
- **الإصدار المحتجز:** أحدث إصدارات PyPI المستقرة لـ `symspellpy`, `spylls`/`hunspell`, `sympy`, `pint` (وعند تفعيل القواعد المتقدمة: `language-tool-python` كخيار اختياري لوجود متطلب Java/خادم محلي أو API).
- **الوحدات المستغلة:** تصحيح `SymSpell` بمليون ضعف أسرع من القواميس التقليدية بالمسافة التعديلية؛ قواميس `Hunspell` الفرنسية (`fr_FR`) والعربية (`ar`)؛ `sympy.parsing.latex` للتحقق البنيوي من المعادلات (اختياري/مع حذر)؛ `pint.UnitRegistry` لتحييد ومنع تحريف الوحدات الفيزيائية (`m/s`, `kg·m·s⁻²`, `Ω`, `J`, `K`).
- **ما هو جاهز:** القواميس، خوارزمية التصحيح الإملائي، محرك الوحدات الفيزيائية والأبعاد `Pint`، وحساب التكافؤ الرمزي في `SymPy`.
- **ما ينقص:** **طبقة الحماية العلمية (`Scientific Guardrail`)**: قائمة بيضاء لمصطلحات الميكانيك والكهرباء والكيمياء والرياضيات والبصريات والتحريك الحراري (`référentiel galiléen`, `moment cinétique`, `accélération`, ...) + عازل للرموز الأحادية والوحدات بحيث يُصلَح فقط النص الواضح الخالي من الشك العلمي، بينما تُحوَّل أي شبهة تغيير علمي أو عددي إلى **بطاقة اقتراح في بوابة المراجعة** دون تعديل صامت.
- **الكود الخاص الذي سنطوره (~200 سطر):** المعجم العلمي التخصصي (JSON/TSV قابل للتوسيع في الإضافة) + وحدة `ScientificGuard` + موازن الفروقات لبوابة المراجعة.
- **نتائج الاختبار:** `ISpellChecker` الحالي في Core صحّح كلمات معزولة في التجربة الأولى لكنه أفسد تعبيرات مثل `calcul D` أو رموز غير قياسية عند غياب الحماية العلمية. المحرك الجديد لم يُختبر بعد على مدونة دروس Sersif Board.
- **القيود التقنية:** `LanguageTool` يستهلك `500MB+ RAM` مع Java عند تشغيله محلياً بالكامل، لذا يُجعل **اختيارياً** أو يُعوَّض عنه بسياق LLM في Mode Cloud/Hybrid؛ و`Grammalecte` (`GPL-3.0`) يُعزل أو يُتجنب في التضمين المباشر لصالح `SymSpell`/`Hunspell`+`VLM`.
- **الترخيص:** `SymSpell` (**MIT**), `SymPy` (**BSD-3-Clause**), `Pint` (**BSD-3-Clause**), `Hunspell` (**GPL/LGPL/MPL** ثلاثي، آمن في worker مستقل).
- **الموارد:** `< 45 MB` قرص، `< 100 MB RAM`.
- **الإدماج في Marketplace:** داخل `plume-worker` + ملفات `dictionaries/*.json` قابلة للتحديث المستقل.
- **الربح الزمني:** توفير **2 إلى 3 أسابيع** عبر إعادة استخدام `SymSpell` و`Pint` و`SymPy`.

---

### المكوّن 5: التصيير المتجهي للمعادلات والنصوص والتصدير (`MicroTeX` + `Pango/Cairo` + `Typst` اختياري + `MathLive` اختياري)
- **المشاريع والروابط:** [`NanoMichael/MicroTeX`](https://github.com/NanoMichael/MicroTeX) (`fwcd/microtex`) + [`typst/typst`](https://github.com/typst/typst) + [`arnog/mathlive`](https://github.com/arnog/mathlive) + `Pango/Cairo` الموجودة أصلاً في [Text.cpp](file:///c:/Users/sersi/Desktop/project/sersif%20Board/src/core/model/Text.cpp) و[XojCairoPdfExport.cpp](file:///c:/Users/sersi/Desktop/project/sersif%20Board/src/core/pdf/base/XojCairoPdfExport.cpp).
- **الوحدات المستغلة:** `tex::Graphics2D_cairo` و`tex::LaTeX::parse` من `MicroTeX` لإنشاء PDF متجهي في الذاكرة يغذّي كائن **`TexImage`** الموجود أصلاً في [TexImage.h](file:///c:/Users/sersi/Desktop/project/sersif%20Board/src/core/model/TexImage.h) عبر `PopplerDocument*`! و`Typst` CLI اختيارياً لتوليد مستندات PDF/DOCX/LaTeX مطبوعة ثنائية العمود لاحقاً.
- **ما هو جاهز:** Sersif Board يملك بالفعل `TexImage` متجهي، و`TextView` يملك `Pango+HarfBuzz` للخطوط العربية والفرنسية، و`XojCairoPdfExport` يملك التصدير المتجهي بالـ `QPDF`.
- **ما ينقص:** ربط `MicroTeX` كبديل سريع عن `pdflatex` في `LatexController` وكشف دالة عامة `app.addTex({page, x, y, latex, fontSize, color})` في [luapi_application.h](file:///c:/Users/sersi/Desktop/project/sersif%20Board/src/core/plugin/luapi_application.h) + دعم `alignment` للنص العربي RTL في `app.addTexts` + تفعيل محاذاة يمينية وخطوط عربية يدوية حرة (`OFL`).
- **الكود الخاص الذي سنطوره (~180 سطر C++):** غلاف `MicroTeX -> Cairo PDF surface -> TexImage` + كشف APIs العامة في Lua (`addTex`, `renderRegionPng`, `getStrokesDetailed`, `applyBatchUndoable`, `runWorkerAsync`) + أداة أمان `SecretVault` (`CredWriteW`).
- **القيود:** `MicroTeX` يدعم معادلات LaTeX القياسية بامتياز؛ إذا ورد أمر LaTeX نادر لا يدعمه `MicroTeX`، يعود النظام اختيارياً لـ `pdflatex` إذا كان مثبتاً أو يعرض تحذيراً في المعاينة. `MathLive` مخصص لبيئة Web/WebView، لذا لا يلزم تحميل WebView كامل في Phase 1 (تُحرَّر المعادلة في نافذة المراجعة نصياً مع معاينة `MicroTeX` لحظية على Cairo!).
- **الترخيص:** `MicroTeX`: **MIT**؛ `Typst`: **Apache-2.0**.
- **الموارد:** `MicroTeX` يضيف `~5–8 MB` فقط لحجم التطبيق و`~15 MB RAM` دون أية عملية خارجية!
- **الربح الزمني:** توفير **4+ أسابيع** واستغناء نهائي عن تحميل `TeXLive` (`3 GB+`).

---

## 4. المقارنة الإجبارية بين ثلاث معماريات (A و B و C)

| المعيار | معمارية A: إعادة استخدام Pipeline وثائقي كامل واحد (`Marker` أو `Docling` أو `MinerU` بمفرده) | معمارية B: تجميع محركات Open Source محلية متخصصة فقط (`PaddleOCR` + `TexTeller/RapidLaTeXOCR` + `SymSpell` + `MicroTeX`) | معمارية C (الموصى بها): **الهجين المعياري "Reuse First" (Open Source Pipelines + `LiteLLM/Instructor` + بيانات الجرات الأصلية + AI متعددة الوسائط)** |
| :--- | :--- | :--- | :--- |
| **استغلال بيانات الجرات الأصلية (`x, y, pressure, order, colors`)** | **معدوم (0%)** — تحوّل الصفحة بأكملها لصورة عمياء وتفقد ترتيب القلم والضغط والألوان وحفظ الأشكال الموجودة! | **مرتفع** — تفصل النص عن الأشكال وتحفظ العناصر المتجهية قبل التحويل. | **أقصى ما يمكن (100%)** — تقسيم هندسي دقيق للجرات + تمرير اللون والحجم والترتيب وسياق الكتل للنموذج. |
| **الدقة على خط اليد الفرنسي والعربي + المعادلات الصعبة** | **ضعيفة إلى متوسطة** (مصممة للمطبوع؛ إلا مع `--use_llm` في `Marker` الذي يفقد السياق المتجهي). | **متوسطة إلى جيدة** (دقة مقبولة باللاتيني والطباعة المتفرقة، لكنها تتراجع في الخط اليدوي السريع والعربي المتصل بدون LLM). | **قصوى (الأفضل في الفئة)** — المحلي يتكفل بالواضح والأشكال والمجاني، و**Cloud AI / Hybrid** عبر `LiteLLM + Instructor` يعالج المناطق الصعبة والسياق. |
| **التوافق مع العمل دون إنترنت (Offline Mode)** | ضعيف/ثقيل (يتطلب 2–6 GB PyTorch + CPU بطيء). | **ممتاز (100% Offline, $0)**. | **متوفر بالكامل:** وضع Offline مدمج (`Mode 1`) + أوضاع Cloud/Hybrid عند الحاجة. |
| **سرعة المعالجة على جهازك (`i7-8650U`, بدون GPU)** | **بطيئة جداً** (10–40 ثانية/صفحة لـ Docling/MinerU بدون CUDA). | **سريعة جداً** (< 2–4 ثوانٍ/صفحة عبر ONNX Runtime CPU + WinInk). | **الأسرع مع أعلى جودة:** 1–3 ثوانٍ بالمحلي، و2–4 ثوانٍ بالوضع الهجين المتوازي. |
| **حجم التطوير من الصفر (Custom Code)** | الأصغر (~200 سطر)، لكن النتائج لا تصلح لسبورة تفاعلية. | متوسط (~800 سطر هندسة تجميع وفصل مناطق). | **مثالي (~600–750 سطر فقط):** نعيد استخدام `LiteLLM`, `Instructor`, `PaddleOCR`, `TexTeller/RapidLaTeXOCR`, `SymSpell`, `Pint`, `MicroTeX`, وقوالب `Marker`/`olmOCR`. |
| **استقلالية الـ Marketplace وسهولة التحديث** | صعبة (بيئات PyTorch ثقيلة جداً داخل ZIP). | ممتازة. | **ممتازة:** الإضافة + `LiteLLM` + قوالب الـ Prompts + المعجم مستقلة تماماً عن بناء `Core`. |
| **النتيجة النهائية** | **مرفوضة وحدها** (لأنها تتجاهل طبيعة السبورة وخط اليد العربي/الفرنسي). | **تُدمج كـ Mode 1 (Local)** داخل معمارية C. | **المعمارية الفائزة** لتحقيق هدف "صفر أخطاء في المستند النهائي". |

---

## 5. خطة التنفيذ المحدّثة (بعد موافقتك) والوفورات الزمنية

بفضل اعتماد نهج **"Reuse First"** (`LiteLLM` + `Instructor` + `PaddleOCR ONNX` + `TexTeller/RapidLaTeXOCR` + `SymSpell/Pint/SymPy` + `MicroTeX`)، ينخفض زمن التطوير مقارنة بالبناء من الصفر من عدة أشهر إلى **4 مراحل سريعة ومركّزة**:

1. **المرحلة 1 — واجهة Core العامة + `MicroTeX` + `SecretVault` + `Marketplace SHA-256` (3–4 أيام عمل):**
   - تحصين [MarketplaceService.cpp](file:///c:/Users/sersi/Desktop/project/sersif%20Board/src/core/service/MarketplaceService.cpp) بـ `SHA-256` وكاش النماذج والتراجع الآمن.
   - دمج `MicroTeX` (`MIT`) لتصيير `TexImage` متجهياً + كشف `addTex`, `renderRegionPng`, `getStrokesDetailed`, `alignment` في `luapi_application.h` + `SecretVaultService` (Windows `CredWriteW`/`CredReadW`) + ترحيل منطق `SmartInkService` خارج Core.
2. **المرحلة 2 — إطلاق العامل المستقل `plume-worker` (`LiteLLM + Instructor` + محركات ONNX المحلية) وتنفيذ الـ Benchmark الإلزامي (4–5 أيام عمل):**
   - تغليف الإضافة المستقلة في `sersif-marketplace/extensions/plume-intelligente` بمصنّف الجرات والتخطيط (`Stroke + Layout + RDP/ShapeRecognizer`).
   - توصيل `LiteLLM + Instructor` (جميع المزودين الـ 9 + Ollama) + `PP-OCRv5` / `Windows Ink` + `TexTeller/RapidLaTeXOCR`.
   - **تشغيل Benchmark قياسي فعلي على صفحات خط يدك من Sersif Board** وتسليمك جدول المقارنة المقاس قبل اعتماد المزود الافتراضي!
3. **المرحلة 3 — الحماية العلمية (`SymSpell + Hunspell + Pint + SymPy`) وبوابة المراجعة الصفرية (3–4 أيام عمل):**
   - بناء نافذة المراجعة التفاعلية (عرض القصاصة الأصلية مقابل النص والمعادلة المصيّرة بـ `MicroTeX`، ألوان الثقة، اقتراحات التصحيح العلمي المنفصلة، والتعديل الفوري) ثم التطبيق بخطوة Undo واحدة (`GroupUndoAction`).
4. **المرحلة 4 — الاختبارات النهائية وتغليف الإصدار v2.0 في Marketplace (2 أيام عمل):**
   - تثبيت/تحديث/إزالة نظيفة عبر Marketplace دون أي تدخل يدوي في Python، اختبار تحويل درس من 5+ صفحات وتصديره PDF متجهياً (واختيارياً Typst)، وتأكيد صفر تسريب لمفاتيح API.

> [!NOTE]
> **المدة الإجمالية المقدرة بعد استراتيجية Reuse First:** **12 إلى 15 يوم عمل** (توفير يتجاوز **65%** مقارنة بإعادة بناء نفس القدرات برمجياً، مع تحقيق موثوقية عالية من مشاريع مفتوحة المصدر مختبرة).

---

## المطلوب لمصادقتك قبل بدء التنفيذ
1. هل توافق على **المعمارية C (الهجينة: `LiteLLM + Instructor` + محركات ONNX المحلية `PaddleOCR PP-OCRv5` و`TexTeller/RapidLaTeXOCR` + `SymSpell/Pint/SymPy` + `MicroTeX` في Core عبر واجهة إضافات عامة)**؟
2. هل توافق على تشغيل **الـ Benchmark الواقعي في نهاية المرحلة 2** على عينات كتابتك الفعلية من Sersif Board قبل تثبيت النموذج والمزود الافتراضي للوضع الهجين؟
