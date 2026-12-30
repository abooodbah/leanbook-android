package io.github.abooodbah.leanbook

import android.os.SystemClock
import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

/**
 * The Contents button is a round button floating at the bottom right, as in
 * LeanMark for Android. Sizes and places are read from the page.
 */
@RunWith(AndroidJUnit4::class)
class ContentsButtonTest {
    @Before
    fun startClean() = Reader.forgetEverything()

    @Test
    fun itIsARoundButtonAtTheBottomRightAndNotInTheTopBar() {
        Reader.prefs().edit().putString("View", "scroll").commit()
        // A long chapter, whose row is far below the screen: the button is 16 px from the bottom.
        Reader.open("thousand-pages.epub").use { scenario ->
            Reader.waitForBook(scenario)
            // While the chapter is still being laid out it is short, and the row is briefly
            // in view; wait until the row has gone below the screen.
            Reader.waitFor(scenario, "document.getElementById('contentsButton').parentNode === document.body")
            assertEquals("", Reader.js(scenario, STYLE))
            assertEquals(false, Reader.js(scenario, "document.querySelector('.toolbar').contains(document.getElementById('contentsButton'))"))
            assertEquals("", Reader.js(scenario, "(function(){var b=document.getElementById('contentsButton'),r=b.getBoundingClientRect(),o=[];" +
                "if(Math.abs(innerWidth-r.right-16)>0.5)o.push('right gap '+(innerWidth-r.right));" +
                "if(Math.abs(innerHeight-r.bottom-16)>0.5)o.push('bottom gap '+(innerHeight-r.bottom));return o.join('; ')})()"))
        }
    }

    @Test
    fun itKeepsItsNameAndItsDialogAttributes() {
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            assertEquals("", Reader.js(scenario, "(function(){var b=document.getElementById('contentsButton'),o=[];" +
                "if(!(b.getAttribute('aria-label')||'').trim())o.push('no name');" +
                "if(b.getAttribute('aria-haspopup')!=='dialog')o.push('haspopup');" +
                "if(b.getAttribute('aria-expanded')!=='false')o.push('expanded');" +
                "if(b.getAttribute('aria-controls')!=='contentsSheet')o.push('controls');return o.join('; ')})()"))
        }
    }

    @Test
    fun itIsHiddenWhileASheetOrTheSettingsAreOpen() {
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            assertEquals(true, shown(scenario))
            Reader.click(scenario, "#contentsButton")
            Reader.waitFor(scenario, "!document.getElementById('contentsSheet').hidden")
            assertEquals(false, shown(scenario))
            Reader.back(scenario)
            Reader.waitFor(scenario, "document.getElementById('contentsSheet').hidden")
            assertEquals(true, shown(scenario))
            Reader.openSettings(scenario)
            assertEquals(false, shown(scenario))
        }
    }

    @Test
    fun aTapOnItOpensTheSheetAndDoesNotTurnThePage() {
        Reader.prefs().edit().putString("View", "paged").commit()
        Reader.open("thousand-pages.epub").use { scenario ->
            Reader.waitForBook(scenario)
            Reader.waitFor(scenario, "document.getElementById('readerPane').dataset.view === 'paged' && Number(document.getElementById('readerPane').dataset.pages) > 2")
            val centre = Reader.js(scenario, "(function(){var r=document.getElementById('contentsButton').getBoundingClientRect();" +
                "return [(r.left+r.right)/2/innerWidth,(r.top+r.bottom)/2/innerHeight].join(',')})()") as String
            val (x, y) = centre.split(",").map { it.toFloat() }
            // The button is inside the page's right fifth, where a tap turns the page.
            assertTrue("x=$x", x > 0.8f)
            Reader.tap(scenario, x, y)
            Reader.waitFor(scenario, "!document.getElementById('contentsSheet').hidden")
            SystemClock.sleep(500)
            assertEquals(0, Reader.page(scenario).first)
        }
    }

    @Test
    fun itCoversNoTextOfAPagedPageAtAnyWidth() {
        val cases = listOf(
            Triple("thousand-pages.epub", emptyMap<String, String>(), "ltr"),
            Triple("thousand-pages.epub", mapOf("PageWidth" to "narrow"), "ltr"),
            Triple("thousand-pages.epub", mapOf("PageWidth" to "full"), "ltr"),
            Triple("thousand-pages.epub", mapOf("Columns" to "2"), "ltr"),
            Triple("arabic-rtl.epub", mapOf("TextSize" to "200"), "rtl"),
            Triple("japanese-vertical.epub", emptyMap<String, String>(), "vertical"),
        )
        for ((book, settings, kind) in cases) {
            for (language in listOf("en", "ja")) {
                for (width in listOf(320, 360, 411)) {
                    Reader.forgetEverything()
                    val edit = Reader.prefs().edit().putString("View", "paged").putString("Language", language)
                    settings.forEach { (name, value) -> edit.putString(name, value) }
                    edit.commit()
                    val label = "$book $settings $kind $language $width dp"
                    Reader.open(book).use { scenario ->
                        Reader.waitForBook(scenario)
                        Reader.waitFor(scenario, "document.getElementById('readerPane').dataset.view === 'paged'")
                        narrowTo(scenario, width)
                        SystemClock.sleep(800)
                        assertEquals(label, "", Reader.js(scenario, NO_OVERLAP))
                    }
                }
            }
        }
    }

    @Test
    fun theEndOfTheScrollingViewClearsIt() {
        Reader.prefs().edit().putString("View", "scroll").commit()
        for (width in listOf(320, 411)) {
            run {
                // A long chapter, so that the view scrolls to an end.
                Reader.open("thousand-pages.epub").use { scenario ->
                    Reader.waitForBook(scenario)
                    narrowTo(scenario, width)
                    // A swipe ends the reader's hold on the place, which a script's scroll does not.
                    Reader.swipeUp(scenario)
                    SystemClock.sleep(500)
                    // The chapter grows as it is laid out; go on to the end until it stops.
                    repeat(8) {
                        Reader.js(scenario, "document.getElementById('docScroller').scrollTop = 1e7")
                        SystemClock.sleep(300)
                    }
                    assertEquals("at the end of a long chapter", "", Reader.js(scenario, "(function(){var s=document.getElementById('docScroller');" +
                        "var long=s.scrollHeight>s.clientHeight+200,end=s.scrollTop+s.clientHeight>=s.scrollHeight-4;" +
                        "return long&&end?'':'scrollTop '+s.scrollTop+', clientHeight '+s.clientHeight+', scrollHeight '+s.scrollHeight})()"))
                    assertEquals("$width dp", "", Reader.js(scenario, "(function(){var b=document.getElementById('contentsButton').getBoundingClientRect(),o=[];" +
                        "['previousChapter','nextChapter','chapterPosition'].forEach(function(id){var n=document.getElementById(id);" +
                        "if(n.hidden)return;var r=n.getBoundingClientRect();" +
                        "if(r.left<b.right&&b.left<r.right&&r.top<b.bottom&&b.top<r.bottom)o.push(id+' is under the button')});" +
                        "var nr=document.getElementById('chapterNav').getBoundingClientRect();" +
                        "if(Math.abs(nr.top-b.bottom-16)>1)o.push('gap above the row '+(nr.top-b.bottom));" +
                        "if(Math.abs(nr.right-b.right-8)>1)o.push('right gap to the row '+(nr.right-b.right));" +
                        "return o.join('; ')})()"))
                }
            }
        }
    }

    /**
     * A section shorter than the screen, in the scrolling view, has its row
     * on the first screen. The button then sits 16 px above the row and
     * covers none of its buttons, and a tap on Next chapter turns the chapter.
     */
    @Test
    fun itClearsTheRowOfAShortSectionInTheScrollingView() {
        for (language in listOf("en", "ja")) {
            for (width in listOf(320, 411)) {
                Reader.forgetEverything()
                Reader.prefs().edit().putString("View", "scroll").putString("Language", language).commit()
                Reader.open("small.epub").use { scenario ->
                    Reader.waitForBook(scenario)
                    narrowTo(scenario, width)
                    SystemClock.sleep(800)
                    val label = "$language $width dp"
                    assertEquals(label, "", Reader.js(scenario, "(function(){var b=document.getElementById('contentsButton').getBoundingClientRect()," +
                        "nr=document.getElementById('chapterNav').getBoundingClientRect(),o=[];" +
                        "if(!(nr.top<innerHeight&&nr.bottom>0))o.push('the row is not on the screen: '+nr.top+' of '+innerHeight);" +
                        "['previousChapter','previousPage','nextPage','nextChapter','chapterPosition'].forEach(function(id){var n=document.getElementById(id);" +
                        "if(!n||n.hidden)return;var r=n.getBoundingClientRect();" +
                        "if(r.left<b.right&&b.left<r.right&&r.top<b.bottom&&b.top<r.bottom)o.push(id+' is under the button')});" +
                        "if(Math.abs(nr.top-b.bottom-16)>1)o.push('gap above the row '+(nr.top-b.bottom));" +
                        "if(Math.abs(nr.right-b.right-8)>1)o.push('right gap to the row '+(nr.right-b.right));" +
                        "var nc=document.getElementById('nextChapter').getBoundingClientRect(),at=document.elementFromPoint((nc.left+nc.right)/2,(nc.top+nc.bottom)/2);" +
                        "if(!at||!document.getElementById('nextChapter').contains(at))o.push('Next chapter is not what a tap at its centre reaches');" +
                        "return o.join('; ')})()"))
                    val start = Reader.spine(scenario)
                    val centre = Reader.js(scenario, "(function(){var r=document.getElementById('nextChapter').getBoundingClientRect();" +
                        "return [(r.left+r.right)/2/innerWidth,(r.top+r.bottom)/2/innerHeight].join(',')})()") as String
                    val (x, y) = centre.split(",").map { it.toFloat() }
                    Reader.tap(scenario, x, y)
                    Reader.waitFor(scenario, "Number(document.getElementById('readerPane').dataset.spine) !== $start")
                    assertTrue(label, Reader.spine(scenario) > start)
                }
            }
        }
    }

    /**
     * In vertical text the scrolling view scrolls sideways and its chapter
     * buttons stay at the bottom of the screen, so the button sits above them
     * as in the paged view.
     */
    @Test
    fun itClearsTheChapterButtonsInTheVerticalScrollingView() {
        for (language in listOf("en", "ja")) {
            for (width in listOf(320, 411)) {
                Reader.forgetEverything()
                Reader.prefs().edit().putString("View", "scroll").putString("Language", language).commit()
                Reader.open("japanese-vertical.epub").use { scenario ->
                    Reader.waitForBook(scenario)
                    narrowTo(scenario, width, frameFits = false)
                    SystemClock.sleep(800)
                    assertEquals("$language $width dp", "", Reader.js(scenario, "(function(){var b=document.getElementById('contentsButton').getBoundingClientRect(),o=[];" +
                        "['previousChapter','nextChapter','chapterPosition'].forEach(function(id){var n=document.getElementById(id);" +
                        "if(n.hidden)return;var r=n.getBoundingClientRect();" +
                        "if(r.left<b.right&&b.left<r.right&&r.top<b.bottom&&b.top<r.bottom)o.push(id+' is under the button')});" +
                        "var nr=document.getElementById('chapterNav').getBoundingClientRect();" +
                        "if(Math.abs(nr.right-b.right-8)>1)o.push('right gap to the row '+(nr.right-b.right));" +
                        "if(Math.abs(nr.top-b.bottom-16)>1)o.push('gap above the row '+(nr.top-b.bottom));" +
                        // The page of vertical text uses the height there is.
                        "var end=document.getElementById('docScroller').getBoundingClientRect().bottom;" +
                        "if(Math.abs(end-nr.bottom-8)>2)o.push('gap below the row '+(end-nr.bottom));" +
                        "if(o.length){var n=document.getElementById('chapterNav').getBoundingClientRect(),p=document.getElementById('readerPane');" +
                        "o.push('button '+[b.left,b.top,b.right,b.bottom].map(Math.round)+', row '+[n.left,n.top,n.right,n.bottom].map(Math.round)+" +
                        "', bottom '+document.documentElement.style.getPropertyValue('--contents-bottom')+', vertical '+p.hasAttribute('data-vertical')+', view '+p.dataset.view+', inner '+innerWidth+'x'+innerHeight)}" +
                        "return o.join('; ')})()"))
                }
            }
        }
    }

    private fun shown(scenario: ActivityScenario<MainActivity>) =
        Reader.js(scenario, "(function(){var b=document.getElementById('contentsButton');" +
            "return getComputedStyle(b).display!=='none'&&b.getClientRects().length>0})()")

    /**
     * Narrows the view to [width] dp and has the page laid out again for it,
     * as a phone of that width would have had it from the start. WebView 69
     * (API 26) keeps the chapter frame at its old width after the view is
     * narrowed, and the page's sheet, which fits itself to the frame there,
     * stays wide with it. So the frame is reset, and the reader fits it again.
     */
    private fun narrowTo(scenario: ActivityScenario<MainActivity>, width: Int, frameFits: Boolean = true) {
        scenario.onActivity { activity ->
            val view = activity.webViewForTest!!
            view.layoutParams = view.layoutParams.apply {
                this.width = (width * activity.resources.displayMetrics.density).toInt()
            }
        }
        Reader.waitFor(scenario, "document.documentElement.clientWidth <= ${width + 2}")
        Reader.js(scenario, "(function(){document.getElementById('chapterFrame').style.width='1px';" +
            "window.dispatchEvent(new Event('resize'));return 1})()")
        // Vertical text in the scrolling view is wider than the screen by design.
        if (frameFits) Reader.waitFor(scenario, "document.getElementById('chapterFrame').getBoundingClientRect().right <= innerWidth")
        SystemClock.sleep(300)
    }

    private companion object {
        /** An empty string when the button is the specified circle. */
        const val STYLE = "(function(){var b=document.getElementById('contentsButton'),s=getComputedStyle(b),r=b.getBoundingClientRect(),o=[];" +
            "if(Math.abs(r.width-48)>0.5||Math.abs(r.height-48)>0.5)o.push('size '+r.width+'x'+r.height);" +
            "if(s.position!=='fixed')o.push('position '+s.position);" +
            "if(s.borderTopLeftRadius!=='50%'&&parseFloat(s.borderTopLeftRadius)<24)o.push('radius '+s.borderTopLeftRadius);" +
            "if(s.borderTopStyle!=='solid'||!(parseFloat(s.borderTopWidth)>0.5&&parseFloat(s.borderTopWidth)<=1))o.push('border '+s.borderTopWidth);" +
            "if(s.boxShadow.indexOf('0px 2px 8px')<0)o.push('shadow '+s.boxShadow);" +
            "var v=b.querySelector('svg');if(!v)o.push('no icon');else{var i=v.getBoundingClientRect();" +
            "if(Math.abs(i.width-20)>0.5||Math.abs(i.height-20)>0.5)o.push('icon '+i.width);" +
            "if(parseFloat(getComputedStyle(v).strokeWidth)!==1.6)o.push('stroke');" +
            "if(v.querySelector('path').getAttribute('d')!=='M2 4h12M2 8h12M2 12h8')o.push('path')}" +
            "return o.join('; ')})()"

        /** The button against the chapter's text area, which is the chapter frame. */
        const val NO_OVERLAP = "(function(){var b=document.getElementById('contentsButton').getBoundingClientRect()," +
            "f=document.getElementById('chapterFrame').getBoundingClientRect(),n=document.getElementById('chapterNav').getBoundingClientRect(),o=[];" +
            "if(f.left<b.right&&b.left<f.right&&f.top<b.bottom&&b.top<f.bottom)o.push('covers the text area: button '+" +
            "[b.left,b.top,b.right,b.bottom].map(Math.round)+' text '+[f.left,f.top,f.right,f.bottom].map(Math.round));" +
            "if(n.left<b.right&&b.left<n.right&&n.top<b.bottom&&b.top<n.bottom)o.push('covers the chapter buttons');" +
            "if(b.right>innerWidth||b.left<0)o.push('off the screen');" +
            "if(Math.abs(innerWidth-b.right-16)>1)o.push('right gap '+(innerWidth-b.right));" +
            "if(Math.abs(n.top-b.bottom-16)>1)o.push('gap above the row '+(n.top-b.bottom));" +
            "if(o.length){var sh=document.getElementById('chapterSheet').getBoundingClientRect();" +
            "o.push('viewport '+innerWidth+'x'+innerHeight+', scroller '+document.getElementById('docScroller').clientWidth+', frame '+[f.left,f.right,f.width].map(Math.round)+', sheet '+[sh.left,sh.top,sh.right,sh.bottom].map(Math.round)+" +
            "', padding '+getComputedStyle(document.getElementById('chapterSheet')).padding)}" +
            "return o.join('; ')})()"
    }
}
