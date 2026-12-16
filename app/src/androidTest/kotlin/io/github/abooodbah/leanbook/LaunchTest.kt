package io.github.abooodbah.leanbook

import android.app.Activity
import android.app.Instrumentation
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.widget.Button
import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import java.util.concurrent.TimeUnit
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class LaunchTest {
    private val instrumentation = InstrumentationRegistry.getInstrumentation()
    private val context = instrumentation.targetContext

    @Test
    fun launcherShowsTheEmptyScreenWithAnOpenButton() {
        val launch = context.packageManager.getLaunchIntentForPackage(context.packageName)
        assertNotNull("the app has a launcher entry", launch)
        ActivityScenario.launch<Activity>(launch!!).use { scenario ->
            scenario.onActivity { activity ->
                assertFalse(activity.isFinishing)
                val open = activity.findViewById<Button>(R.id.open_button)
                assertNotNull("the screen has an Open button", open)
                assertEquals(context.getString(R.string.open_book), open.text.toString())
                assertTrue("the Open button is shown", open.isShown)
            }
        }
    }

    /** The Open button asks the system's file picker for an EPUB book. */
    @Test
    fun theOpenButtonUsesTheSystemFilePicker() {
        val picked = Uri.parse("content://example.files/book.epub")
        var asked: Intent? = null
        val monitor = object : Instrumentation.ActivityMonitor() {
            override fun onStartActivity(intent: Intent): Instrumentation.ActivityResult? {
                if (intent.action != Intent.ACTION_OPEN_DOCUMENT) return null
                asked = intent
                return Instrumentation.ActivityResult(Activity.RESULT_OK, Intent().setData(picked))
            }
        }
        instrumentation.addMonitor(monitor)
        try {
            ActivityScenario.launch(MainActivity::class.java).use { scenario ->
                scenario.onActivity { activity -> activity.findViewById<Button>(R.id.open_button).performClick() }
                instrumentation.waitForIdleSync()
                val intent = asked
                assertNotNull("the picker was asked", intent)
                assertTrue(intent!!.hasCategory(Intent.CATEGORY_OPENABLE))
                assertArrayEquals(
                    arrayOf("application/epub+zip", "application/octet-stream"),
                    intent.getStringArrayExtra(Intent.EXTRA_MIME_TYPES),
                )
                val deadline = System.nanoTime() + TimeUnit.SECONDS.toNanos(5)
                var got: Uri? = null
                while (got == null && System.nanoTime() < deadline) {
                    scenario.onActivity { got = it.pickedForTest }
                    if (got == null) Thread.sleep(50)
                }
                assertEquals(picked, got)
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
