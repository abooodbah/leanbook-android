package io.github.abooodbah.leanbook

import java.io.File
import javax.xml.parsers.DocumentBuilderFactory
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.w3c.dom.Element

/**
 * The app's own text in values/strings.xml, and its Simplified Chinese,
 * Japanese and Russian in values-zh-rCN, values-ja and values-ru. Those take the desktop's words
 * (the tables in assets/reader/text.js) and nothing else; every other string
 * stays English and is listed here.
 */
class AppStringsTest {
    private val res = File("src/main/res")

    @Test
    fun englishIsTheDesktopsWhereTheDesktopHasTheSentence() {
        val english = strings("values")
        val desktop = desktopTables().getValue("en")
        FROM_DESKTOP.forEach { (name, key) -> assertEquals(name, desktop.getValue(key), english[name]) }
    }

    @Test
    fun everyTranslationIsTheDesktopsWordForWord() {
        val english = strings("values")
        val desktop = desktopTables()
        for ((folder, language) in TRANSLATED) {
            val translated = strings(folder)
            assertTrue("$folder translates something", translated.isNotEmpty())
            translated.forEach { (name, text) ->
                val key = desktop.getValue("en").entries.firstOrNull { (key, value) ->
                    value == english[name] && desktop.getValue(language)[key] == text
                }?.key
                assertTrue("$folder/$name is not the desktop's $language for \"${english[name]}\": $text", key != null)
            }
        }
    }

    @Test
    fun theAndroidOnlyStringsStayEnglish() {
        val english = strings("values").keys - "app_name"
        for ((folder, _) in TRANSLATED) {
            assertEquals(folder, ANDROID_ONLY, english - strings(folder).keys)
        }
    }

    @Test
    fun eachFolderNamesItsLanguageAsThePageDoes() {
        assertEquals("en", language("values"))
        assertEquals("zh-CN", language("values-zh-rCN"))
        assertEquals("ja", language("values-ja"))
        assertEquals("ru", language("values-ru"))
    }

    // The Language choice can show Chinese, Japanese or Russian on a phone set to
    // English. From a bundle, Google Play installs only the phone's own
    // languages unless the split is off.
    @Test
    fun thePlayBundleKeepsEveryLanguage() {
        val build = File("build.gradle.kts").readText()
        assertTrue(Regex("""bundle\s*\{\s*language\s*\{\s*enableSplit\s*=\s*false\s*\}\s*\}""").containsMatchIn(build))
    }

    private fun strings(folder: String, file: String = "strings.xml"): Map<String, String> {
        val path = File(res, "$folder/$file")
        if (!path.exists()) return emptyMap()
        val document = DocumentBuilderFactory.newInstance().newDocumentBuilder().parse(path)
        val nodes = document.getElementsByTagName("string")
        return (0 until nodes.length).associate { index ->
            val node = nodes.item(index) as Element
            node.getAttribute("name") to unescape(node.textContent)
        }
    }

    private fun language(folder: String): String? = strings(folder, "language.xml")["interface_language"]

    private fun unescape(text: String) = text.replace("\\'", "'").replace("\\\"", "\"")

    /** The tables of text.js: language, then key to text. */
    private fun desktopTables(): Map<String, Map<String, String>> {
        val tables = HashMap<String, MutableMap<String, String>>()
        var current: MutableMap<String, String>? = null
        val start = Regex("""^    "?([a-zA-Z-]+)"?: \{$""")
        val entry = Regex("""^      (".*": ".*"),?$""")
        for (line in File("src/main/assets/reader/text.js").readLines()) {
            val opened = start.find(line)
            val pair = entry.find(line)
            when {
                opened != null -> current = HashMap<String, String>().also { tables[opened.groupValues[1]] = it }
                line.startsWith("    }") -> current = null
                pair != null && current != null -> {
                    val json = JSONObject("{" + pair.groupValues[1] + "}")
                    json.keys().forEach { current[it] = json.getString(it) }
                }
            }
        }
        assertEquals(setOf("en", "zh-CN", "ja", "ru"), tables.keys)
        assertTrue(tables.getValue("en").size > 100)
        return tables
    }

    private companion object {
        val TRANSLATED = listOf("values-zh-rCN" to "zh-CN", "values-ja" to "ja", "values-ru" to "ru")

        /** Android strings that are the desktop's sentence, by its key. */
        val FROM_DESKTOP = mapOf(
            "empty_title" to "empty.title",
            "empty_message" to "empty.message",
            "open_book" to "empty.openButton",
        )

        /** No desktop translation: English in every language, for the maintainer to have translated. */
        val ANDROID_ONLY = setOf(
            "no_file_picker",
            "no_app_for_link",
            "webview_missing",
        )
    }
}
