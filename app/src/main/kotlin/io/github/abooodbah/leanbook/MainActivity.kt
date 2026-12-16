package io.github.abooodbah.leanbook

import android.app.Activity
import android.content.ActivityNotFoundException
import android.content.Intent
import android.content.res.Configuration
import android.graphics.Typeface
import android.net.Uri
import android.os.Bundle
import android.view.Gravity
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.view.ViewGroup.LayoutParams.WRAP_CONTENT
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView
import android.widget.Toast
import kotlin.math.roundToInt

/**
 * LeanBook's one screen. For now it shows the empty page with an Open
 * button; the reader page comes with the core (docs/SPEC.md).
 */
class MainActivity : Activity() {
    /** The book the user picked last. Read by the instrumented tests. */
    internal var pickedForTest: Uri? = null
        private set

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val dp = resources.displayMetrics.density
        val padding = (24 * dp).roundToInt()
        val colors = Themes.colors("system", isNight())
        val content = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(padding, padding, padding, padding)
            setBackgroundColor(colors.surface)
        }
        content.addView(text(getString(R.string.app_name), 14f, bold = true))
        content.addView(text(getString(R.string.empty_title), 22f, bold = true))
        content.addView(text(getString(R.string.empty_message), 16f, bold = false))
        val open = Button(this).apply {
            id = R.id.open_button
            text = getString(R.string.open_book)
            isAllCaps = false
            setOnClickListener { pickBook() }
        }
        content.addView(open, LinearLayout.LayoutParams(WRAP_CONTENT, WRAP_CONTENT).apply { topMargin = padding })
        setContentView(content, LinearLayout.LayoutParams(MATCH_PARENT, MATCH_PARENT))
    }

    private fun text(value: String, size: Float, bold: Boolean) = TextView(this).apply {
        text = value
        textSize = size
        gravity = Gravity.CENTER
        setTextColor(getColor(R.color.ink))
        if (bold) typeface = Typeface.DEFAULT_BOLD
        setPadding(0, (8 * resources.displayMetrics.density).roundToInt(), 0, 0)
    }

    private fun pickBook() {
        val pick = Intent(Intent.ACTION_OPEN_DOCUMENT)
            .addCategory(Intent.CATEGORY_OPENABLE)
            .setType("*/*")
            .putExtra(Intent.EXTRA_MIME_TYPES, PICKER_TYPES)
        try {
            @Suppress("DEPRECATION")
            startActivityForResult(pick, REQUEST_OPEN)
        } catch (error: ActivityNotFoundException) {
            Toast.makeText(this, R.string.no_file_picker, Toast.LENGTH_LONG).show()
        }
    }

    @Deprecated("Activity result API from the platform; AndroidX is not used.")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        @Suppress("DEPRECATION")
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == REQUEST_OPEN && resultCode == RESULT_OK) pickedForTest = data?.data
    }

    private fun isNight(): Boolean =
        resources.configuration.uiMode and Configuration.UI_MODE_NIGHT_MASK == Configuration.UI_MODE_NIGHT_YES

    internal companion object {
        const val REQUEST_OPEN = 1

        /** EPUB books, and files some apps label only as generic data. */
        val PICKER_TYPES = arrayOf("application/epub+zip", "application/octet-stream")
    }
}
