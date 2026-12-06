#include "inbox.h"

#include <stdlib.h>
#include <string.h>

#ifdef _MSC_VER
  #define strdup _strdup
#endif

static char const kBodyAr []
  = "مَرْحَبًا بِالفَرِيقِ، تَمَّ تَحْدِيثُ عَرْضِ الفَقَرَاتِ فِي v0.4.2 ضِمْنَ PR #418 "
    "لِدَعْمِ التَّشْكِيلِ الكَامِلِ وَلَام-أَلِف (لَا / إِلَّا) مَعَ مُحَاذَاةِ المُرَبَّعِ مُتَعَدِّدِ الأَسْطُرِ.";
static char const kReplyAr [] = "شُكْرًا نُورَة، رَاجَعْتُ PR #418 وَالمُؤَشِّرُ يَتَحَرَّكُ بِثَبَاتٍ فِي v0.4.2.";

static char const kBodyHe []
  = "שָׁלוֹם לַצֶּוֶת, בָּדַקְנוּ אֶת זְרִימַת הַמִּיקוּד וְהַנִּקּוּד בְּ־v0.4.2 בְּשָׁעָה 14:30 UTC. "
    "כָּל הַכַּפְתּוֹרִים וְהַתֵּיבוֹת מְדַוְּחִים Culture מְדוּיָק.";
static char const kReplyHe [] = "תּוֹדָה נוֹעָה, הַבְּדִיקָה בְּ־14:30 UTC עָבְרָה בְּהַצְלָחָה בְּ־v0.4.2.";

static char const kBodyFa []
  = "ما می\xE2\x80\x8Cخواهیم در نسخهٔ جدید برنامه\xE2\x80\x8Cها، جداسازی کلمه\xE2\x80\x8Cها با نیم\xE2\x80\x8Cفاصله "
    "دقیق بماند "
    "و میان «می\xE2\x80\x8Cشود»، «کتاب\xE2\x80\x8Cها» و «گفت\xE2\x80\x8Cوگو» پرش اشتباه رخ ندهد.";
static char const kReplyFa []
  = "بسیار عالی، خط\xE2\x80\x8Cشکنی و انتخاب واژه\xE2\x80\x8Cها با نیم\xE2\x80\x8Cفاصله در ویرایشگر بررسی شد.";

static char const kBodyUr []
  = "پروجیکٹ زینٹ کے نئے ورژن میں نستعلیق کی ترچھی لکیریں، زیر و زبر اور لمبے حروف بغیر کٹے ہوئے صاف دکھائی دیتے ہیں۔";
static char const kReplyUr [] = "شکریہ عائشہ، نستعلیق کے تمام الفاظ اور حرکات مکمل طور پر واضح ہیں۔";

static char const kBodyCkb []
  = "سڵاو، تکایە دڵنیابە لە پیتەکانی ڕ و ڵ و ێ و ۆ و ە لە ناو سندووقی دەقی فرەدێڕدا بە جوانی دەردەکەون و جیا دەبنەوە.";
static char const kReplyCkb [] = "سڵاو ڕێبین، هەموو پیتە کوردییەکان بە دروستی پیشان دەدرێن.";

static char const kBodyUg []
  = "ئەسسالامۇئەلەيكۇم، يېڭى نۇسخىدا ئې، ئۆ، ئۈ قاتارلىق ھەرپلەر ۋە ئۇلانغان سۆزلەر توغرا شەكىللىنىپ كۆرۈنمەكتە.";
static char const kReplyUg []  = "ياخشى، ئۇيغۇرچە تېكىست كىرگۈزۈش ۋە سۆز تاللاش نورمال ئىشلەۋاتىدۇ.";

static char const kBodySyr []  = "ܫܠܡܐ ܠܟܠܟܘܢ܆ ܗܢܐ ܢܣܝܘܢܐ ܡܚܘܐ ܕܟܬܝܒܬܐ ܣܘܪܝܝܬܐ ܡܬܚܒܪܐ ܫܦܝܪܐܝܬ ܒܓܘ ܡܚܙܝܬܐ ܕܡܠܠܐ.";
static char const kReplySyr [] = "ܬܘܕܝ ܡܪܝܡ܆ ܟܠܗܘܢ ܐܬܘܬܐ ܫܦܝܪܐܝܬ ܡܬܚܙܝܢ.";

static char const kBodyDv []   = "ސަލާމް! މި ޓެސްޓުން ދައްކައިދެނީ ދިވެހި ބަހުގެ އަކުރުތަކާއި މަތީ އަދި ތިރީ ފިލިތައް ރަނގަޅަށް ލިޔެވޭކަމެވެ.";
static char const kReplyDv []  = "ޝުކުރިއްޔާ، ތާނަ ލިޔުންތައް ރަނގަޅަށް ފެނެއެވެ.";

static char const kBodyTh []
  = "ระบบตัดคำภาษาไทยต้องแยกคำอัตโนมัติได้แม้ไม่มีช่องว่างระหว่างคำและไม่ตัดสระบนล่าง"
    "หรือวรรณยุกต์ขาดออกจากพยัญชนะต้นในกล่องข้อความหลายบรรทัด";
static char const kReplyTh [] = "ทดสอบการเลื่อนเคอร์เซอร์ทีละคำด้วยปุ่ม Ctrl และลูกศรเรียบร้อยแล้ว";

static char const kBodyMy []
  = "မင်္ဂလာပါ၊ မြန်မာယူနီကုဒ်စာပိုဒ်များတွင် ကင်းစီးနှင့် ရရစ် ဝဆွဲ ယပင့် စသည့် ဗျည်းတွဲများကို "
    "ပြတ်တောက်မှုမရှိဘဲ ဖော်ပြနိုင်ပါသည်။";
static char const kReplyMy [] = "ကျေးဇူးတင်ပါတယ်၊ စာသားအားလုံး မှန်ကန်စွာ ပြသနေပါပြီ။";

static char const kBodyKm []
  = "សួស្តីក្រុមការងារ អត្ថបទភាសាខ្មែរដែលមានជើងព្យញ្ជនៈត្រួតគ្នា និងស្រៈពេញតួ"
    "ត្រូវបានបង្ហាញយ៉ាងច្បាស់ក្នុងប្រអប់សារជាច្រើនបន្ទាត់។";
static char const kReplyKm [] = "សូមអរគុណ ជើងព្យញ្ជនៈទាំងអស់បង្ហាញបានត្រឹមត្រូវ។";

static char const kBodyBo []
  = "བཀྲ་ཤིས་བདེ་ལེགས། ཚེག་་བར་དང་བརྩེགས་ཡིག་མཐོ་བ་རྣམས་སྟེང་འོག་མི་ཆད་པར་གསལ་པོར་མཐོང་ཐུབ་ལ་"
    "སྐད་གཏོང་ཡང་ཡང་དག་པོར་འགྲོ་གི་འདུག";
static char const kReplyBo [] = "ཐུགས་རྗེ་ཆེ། བརྩེགས་ཡིག་དང་ཚེག་ཤད་ཚང་མ་ཡང་དག་འདུག";

static char const kBodyHi []
  = "नमस्ते टीम, देवनागरी में क्ष, त्र, ज्ञ तथा रेफ और इ-कार जैसी मात्राएँ अब बहु-पंक्ति संपादक में स्पष्ट रूप से जुड़ती हैं।";
static char const kReplyHi [] = "धन्यवाद अनन्या, सभी संयुक्ताक्षर और मात्राएँ सही दिख रही हैं।";

static char const kFamilySubject []
  = "கொ / கௌ + বাংলা যুক্তাক্ষর + \xF0\xB0\xBB\x9D + "
    "\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x91\xA7\xE2\x80\x8D\xF0\x9F\x91\xA6";
static char const kBodyTa []
  = "தமிழ் இரட்டைக் கொம்பு (கொ, கௌ) மற்றும் বাংলা নৌকা যুক্তাক্ষর সহ 4-byte SIP \xF0\xB0\xBB\x9D "
    "\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x91\xA7\xE2\x80\x8D\xF0\x9F\x91\xA6 "
    "কার্সার ও ক্লিপবোর্ড পরীক্ষায় পাশ করেছে।";
static char const kReplyTa []
  = "Verified split vowels (கொ/கௌ/নৌকা), 4-byte \xF0\xB0\xBB\x9D, and ZWJ "
    "\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x91\xA7\xE2\x80\x8D\xF0\x9F\x91\xA6 clusters.";

InboxThread const kInboxThreads [] = {
  {"ar-SA",  "Arabic · RTL + Tashkeel",                   "نُورَة القَحْطَانِي",             "نق", "مُرَاجَعَةُ إِصْدَارِ v0.4.2 لِمُحَرِّكِ النُّصُوصِ",                 kBodyAr,  kReplyAr,
   "09:42",                                                                                                                                                                    CAT_RTL,     true },
  {"he-IL",  "Hebrew · RTL + Niqqud",                     "נוֹעָה בֶּן־דָּוִד",               "נב", "בְּדִיקַת נְגִישׁוּת UIA בְּגִרְסָה v0.4.2",                    kBodyHe,  kReplyHe,  "09:30",
   CAT_RTL,                                                                                                                                                                                 true },
  {"fa-IR",  "Persian · RTL + ZWNJ",                      "سارا محمدی",                "سم", "بررسی فاصلهٔ مجازی (ZWNJ) در برنامه\xE2\x80\x8Cها", kBodyFa,
   kReplyFa,                                                                                                                                                          "09:15", CAT_RTL,     true },
  {"ur-PK",  "Urdu · Nastaliq Cascading",                 "عائشہ صدیقی",               "عص", "نستعلیق خطاطی اور سطروں کی مکمل بلندی",            kBodyUr,
   kReplyUr,                                                                                                                                                          "08:58", CAT_RTL,     true },
  {"ckb-IQ", "Central Kurdish · Sorani RTL",              "ڕێبین ئازاد",               "ڕئ", "پشکنینی پیتە تایبەتەکانی سۆرانی",                  kBodyCkb,
   kReplyCkb,                                                                                                                                                         "08:41", CAT_RTL,     true },
  {"ug-CN",  "Uyghur · Arabic Script RTL",                "ئەخمەت قاسىم",              "ئق", "ئۇيغۇرچە يېزىقتىكى سوزۇق تاۋۇشلار سىنىقى",         kBodyUg,
   kReplyUg,                                                                                                                                                          "08:20", CAT_RTL,     true },
  {"syr-SY", "Syriac · Estrangelo RTL",                   "ܡܪܝܡ ܐܦܪܝܡ",                "ܡܐ", "ܒܨܬܐ ܕܣܦܪܐ ܣܘܪܝܝܐ ܒܟܬܒܐ",                          kBodySyr, kReplySyr, "07:55",
   CAT_RTL,                                                                                                                                                                                 true },
  {"dv-MV",  "Divehi · Thaana RTL",                       "އާމިނަތު ޝާފިއު",                  "އޝ", "ތާނަ އަކުރުތަކާއި ފިލިތައް ޓެސްޓުކުރުން",                            kBodyDv,  kReplyDv,  "07:40", CAT_RTL,
   true                                                                                                                                                                                          },
  {"th-TH",  "Thai · Continuous Script Segmentation",     "พิมพ์ชนก วัฒนกุล",              "พว", "การแบ่งคำภาษาไทยและการวางวรรณยุกต์ซ้อนชั้น",
   kBodyTh,                                                                                                                                                kReplyTh,  "07:12", CAT_BRAHMIC, false},
  {"my-MM",  "Myanmar · Kinzi & Medials",                 "သီရိမွန်",                      "သမ", "မြန်မာစာလုံးပေါင်းနှင့် ဗျည်းတွဲများ စစ်ဆေးခြင်း",             kBodyMy,  kReplyMy,
   "06:50",                                                                                                                                                                    CAT_BRAHMIC, false},
  {"km-KH",  "Khmer · Subscript Coeng Stacks",            "សុខា ចាន់តារា",               "សច", "ការត្រួតពិនិត្យជើងព្យញ្ជនៈ និងស្រៈផ្សំជាភាសាខ្មែរ",            kBodyKm,
   kReplyKm,                                                                                                                                                          "06:34", CAT_BRAHMIC, false},
  {"bo-CN",  "Tibetan · Stacked Roots & Tsheg",           "བསྟན་འཛིན་ཆོས་སྒྲོན།",            "བཆ", "བོད་ཡིག་མགོ་ཅན་དང་འདོགས་ཅན་གྱི་བརྩེགས་ཡིག་བརྟག་དཔྱད།",
   kBodyBo,                                                                                                                                                kReplyBo,  "06:10", CAT_BRAHMIC, false},
  {"hi-IN",  "Hindi · Devanagari Conjuncts",              "अनन्या शर्मा",                "अश", "संयुक्ताक्षर और मात्राओं की सटीक पंक्ति-ऊँचाई जांच",         kBodyHi,
   kReplyHi,                                                                                                                                                          "05:45", CAT_BRAHMIC, false},
  {"ta-IN",  "Tamil & Bengali · Split Matras, SIP & ZWJ", "கார்த்திக் ராஜன் / অর্পিতা দাস", "கர", kFamilySubject,                                     kBodyTa,
   kReplyTa,                                                                                                                                                          "05:20", CAT_BRAHMIC, false},
};

int const kInboxThreadCount = ( int ) (sizeof(kInboxThreads) / sizeof(kInboxThreads [0]));

bool      inbox_matches_filter(int filter, InboxThread const *t) {
	if (!t || filter == CAT_ALL) return true;
	return ( int ) t->category == filter;
}

int inbox_first_visible(int filter) {
	for (int i = 0; i < kInboxThreadCount; i++)
		if (inbox_matches_filter(filter, &kInboxThreads [i])) return i;
	return 0;
}

char const *inbox_reply_text(InboxState const *s, int index) {
	if (index < 0 || index >= kInboxThreadCount) return "";
	return s->reply_bufs [index] ? s->reply_bufs [index] : kInboxThreads [index].reply_draft;
}

void inbox_set_reply(InboxState *s, int index, char const *text) {
	if (index < 0 || index >= kInboxThreadCount) return;
	free(s->reply_bufs [index]);
	s->reply_bufs [index] = text ? strdup(text) : strdup("");
}

void inbox_free(InboxState *s) {
	for (int i = 0; i < kInboxThreadCount; i++) {
		free(s->reply_bufs [i]);
		s->reply_bufs [i] = NULL;
	}
}
