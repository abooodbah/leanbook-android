package io.github.abooodbah.leanbook

import android.app.Activity
import android.app.Instrumentation
import android.content.Intent
import android.content.pm.PackageManager
import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class LaunchTest {
    private val instrumentation = Reader.instrumentation
    private val context = Reader.context

    @Before
    fun startClean() = Reader.forgetEverything()

    /** The launcher shows the desktop's empty page, with its Open button, in the reader page. */
    @Test
    fun launcherShowsTheEmptyPageWithAnOpenButton() {
        val launch = context.packageManager.getLaunchIntentForPackage(context.packageName)
        assertNotNull("the app has a launcher entry", launch)
        @Suppress("UNCHECKED_CAST")
        (ActivityScenario.launch<Activity>(launch!!) as ActivityScenario<MainActivity>).use { scenario ->
            Reader.waitForEmpty(scenario)
            assertEquals(context.getString(R.string.empty_title), Reader.text(scenario, "#stateTitle"))
            assertEquals(context.getString(R.string.open_book), Reader.text(scenario, "#stateOpenButton")?.trim())
            assertEquals(true, Reader.js(scenario, "document.getElementById('stateOpenButton').getClientRects().length > 0"))
        }
    }

    /** The page's Open button asks the system's file picker for an EPUB book, and opens what it gives. */
    @Test
    fun theOpenButtonUsesTheSystemFilePicker() {
        val picked = BookProvider.file("small.epub")
        var asked: Intent? = null
        val monitor = object : Instrumentation.ActivityMonitor() {
            override fun onStartActivity(intent: Intent): Instrumentation.ActivityResult? {
                if (intent.action != Intent.ACTION_OPEN_DOCUMENT) return null
                asked = intent
                val result = Intent().setData(picked).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
                return Instrumentation.ActivityResult(Activity.RESULT_OK, result)
            }
        }
        instrumentation.addMonitor(monitor)
        try {
            ActivityScenario.launch(MainActivity::class.java).use { scenario ->
                Reader.waitForEmpty(scenario)
                Reader.click(scenario, "#stateOpenButton")
                Reader.waitUntil("the picker") { asked != null }
                val intent = asked!!
                assertTrue(intent.hasCategory(Intent.CATEGORY_OPENABLE))
                assertArrayEquals(
                    arrayOf("application/epub+zip", "application/octet-stream"),
                    intent.getStringArrayExtra(Intent.EXTRA_MIME_TYPES),
                )
                Reader.waitUntil("the picked book") { Reader.onActivity(scenario) { it.pickedForTest } == picked }
                Reader.waitForBook(scenario)
                assertEquals("The Lantern Keeper", Reader.text(scenario, "#fileName"))
            }
        } finally {
            instrumentation.removeMonitor(monitor)
        }
    }

    @Test
    fun installedAppHoldsNoPermissions() {
        val info = context.packageManager
            .getPackageInfo(context.packageName, PackageManager.GET_PERMISSIONS)
        assertEquals(emptyList<String>(), info.requestedPermissions?.toList().orEmpty())
    }
}
