package droidmony

/** The languages Droidmony speaks. Every text stands in the code in all of them, side by side; the compiler finds one that is missing. */
enum class Tongue { EN, JA, ZH;
    operator fun <T> invoke(en: T, ja: T, zh: T): T = when (this) { EN -> en; JA -> ja; ZH -> zh }
    companion object { fun of(language: String) = when (language) { "ja" -> JA; "zh" -> ZH; else -> EN } }
}
