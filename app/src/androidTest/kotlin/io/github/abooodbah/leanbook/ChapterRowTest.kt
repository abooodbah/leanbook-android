package io.github.abooodbah.leanbook

import android.os.SystemClock
import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertEquals
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

/**
 * The chapter and page buttons are one row on a phone: previous chapter,
 * previous page, the position, next page, next chapter. The four buttons are
 * icons with targets of at least 44 by 44 px, and keep their names for
 * TalkBack. The rectangles are read from the page.
 */
@RunWith(AndroidJUnit4::class)
class ChapterRowTest {
    @Before
    fun startClean() = Reader.forgetEverything()

    @Test
    fun pagedViewIsOneRowAtEveryWidthAndLanguage() {
        for (language in listOf("en", "zh-CN", "ja")) {
            for (width in listOf(320, 360, 411)) {
                check("paged", language, width, 100, "thousand-pages.epub")
            }
        }
    }

    @Test
    fun scrollingViewIsOneRowAtEveryWidthAndLanguage() {
        for (language in listOf("en", "zh-CN", "ja")) {
            for (width in listOf(320, 360, 411)) {
                check("scroll", language, width, 100, "thousand-pages.epub")
            }
        }
    }

    @Test
    fun theRowHoldsAtTheLargestFontSize() {
        for (view in listOf("paged", "scroll")) {
            check(view, "en", 320, 200, "thousand-pages.epub")
            check(view, "ja", 320, 200, "thousand-pages.epub")
        }
    }

    @Test
    fun aRightToLeftBookHasChevronsThatPointTheRightWay() {
        Reader.prefs().edit().putString("View", "paged").putString("TextSize", "200").commit()
        Reader.open("arabic-rtl.epub").use { scenario ->
            Reader.waitForBook(scenario)
            Reader.waitFor(scenario, "document.getElementById('chapterNav').dir === 'rtl'")
            assertEquals("none", flip(scenario, "nextPage"))
            assertEquals("none", flip(scenario, "nextChapter"))
            assertEquals("matrix(-1, 0, 0, 1, 0, 0)", flip(scenario, "previousPage"))
            assertEquals("matrix(-1, 0, 0, 1, 0, 0)", flip(scenario, "previousChapter"))
        }
        Reader.prefs().edit().clear().commit()
        Reader.prefs().edit().putString("View", "paged").commit()
        Reader.open("thousand-pages.epub").use { scenario ->
            Reader.waitForBook(scenario)
            assertEquals("none", flip(scenario, "previousPage"))
            assertEquals("none", flip(scenario, "previousChapter"))
            assertEquals("matrix(-1, 0, 0, 1, 0, 0)", flip(scenario, "nextPage"))
            assertEquals("matrix(-1, 0, 0, 1, 0, 0)", flip(scenario, "nextChapter"))
        }
    }

    private fun flip(scenario: ActivityScenario<MainActivity>, id: String) =
        Reader.js(scenario, "getComputedStyle(document.getElementById('$id'),'::before').transform") as String

    private fun check(view: String, language: String, width: Int, zoom: Int, book: String) {
        Reader.forgetEverything()
        Reader.prefs().edit().putString("Language", language).putString("View", view).commit()
        val label = "$view view, $language, $width dp, text $zoom%"
        Reader.open(book).use { scenario ->
            Reader.waitForBook(scenario)
            scenario.onActivity { activity ->
                val webView = activity.webViewForTest!!
                webView.layoutParams = webView.layoutParams.apply {
                    this.width = (width * activity.resources.displayMetrics.density).toInt()
                }
                webView.settings.textZoom = zoom
            }
            Reader.waitFor(scenario, "document.documentElement.clientWidth <= $width")
            SystemClock.sleep(500)
            assertEquals(label, "", Reader.js(scenario, PROBE))
        }
    }

    private companion object {
        /** An empty string when the row is right, else what is wrong. */
        const val PROBE = "(function(){var out=[],nav=document.getElementById('chapterNav');" +
            "var shown=['previousChapter','previousPage','chapterPosition','nextPage','nextChapter']" +
            ".map(function(id){return document.getElementById(id)}).filter(function(n){return !n.hidden});" +
            "var rects=shown.map(function(n){return n.getBoundingClientRect()});" +
            "var top=Math.min.apply(null,rects.map(function(r){return r.top}));" +
            "var bottom=Math.max.apply(null,rects.map(function(r){return r.bottom}));" +
            "var buttons=shown.filter(function(n){return n.tagName==='BUTTON'});" +
            "if(buttons.length<2)out.push('buttons '+buttons.length);" +
            "var navRect=nav.getBoundingClientRect();" +
            "if(navRect.left<0||navRect.right>innerWidth+0.5)out.push('row leaves the screen');" +
            "buttons.forEach(function(n){var r=n.getBoundingClientRect();" +
            "if(r.width<43.5||r.height<43.5)out.push(n.id+' is '+r.width+'x'+r.height);" +
            "if(r.left<-0.5||r.right>innerWidth+0.5)out.push(n.id+' is off screen');" +
            "if(!n.textContent.trim())out.push(n.id+' has no name');" +
            "var icon=getComputedStyle(n,'::before');if(icon.content==='none'||parseFloat(icon.width)!==16)out.push(n.id+' has no icon')});" +
            "var mask=function(id){var c=getComputedStyle(document.getElementById(id),'::before');return c.webkitMaskImage||c.maskImage};" +
            "if(mask('previousChapter')===mask('previousPage'))out.push('chapter and page buttons have the same icon');" +
            "if(mask('previousChapter')!==mask('nextChapter')||mask('previousPage')!==mask('nextPage'))out.push('previous and next icons differ');" +
            "var p=document.getElementById('chapterPosition');" +
            "if(!p.textContent.trim())out.push('no position');" +
            "if(p.scrollWidth>p.clientWidth+1)out.push('position is cut off sideways');" +
            "var centre=function(r){return (r.top+r.bottom)/2};" +
            "rects.forEach(function(r,i){if(Math.abs(centre(r)-centre(rects[0]))>(rects[0].height/2+1)&&r.height<=60)out.push(shown[i].id+' is on another row')});" +
            "if(bottom-top>110)out.push('row is '+(bottom-top)+' px high');" +
            "for(var i=1;i<rects.length;i++){var a=rects[i-1],b=rects[i];" +
            "if(a.left<b.right&&b.left<a.right&&a.top<b.bottom&&b.top<a.bottom)out.push(shown[i-1].id+' overlaps '+shown[i].id)}" +
            "var frame=document.getElementById('chapterFrame').getBoundingClientRect();" +
            "if(document.getElementById('readerPane').dataset.view==='paged'&&frame.bottom>navRect.top+1)out.push('page runs under the row');" +
            "return out.join('; ')})()"
    }
}
