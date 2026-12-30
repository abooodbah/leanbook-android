# Data safety answers

Play Console > App content > Data safety. LeanBook has no internet
permission and no third-party code that collects data, so every answer is
"no".

| Question | Answer |
| --- | --- |
| Does your app collect or share any of the required user data types? | No |
| Is all of the user data collected by your app encrypted in transit? | Not applicable: no data is collected or sent. |
| Do you provide a way for users to request that their data is deleted? | Not applicable: no data is collected. |

Why "no" is accurate:

- The manifest requests no permissions. Without `android.permission.INTERNET`
  the app cannot open network connections. CI checks the release APK for
  this on every pull request.
- WebView's own usage metrics upload is turned off in the manifest
  (`android.webkit.WebView.MetricsOptOut`), and Safe Browsing lookups are
  off (`android.webkit.WebView.EnableSafeBrowsing`).
- No analytics, crash reporting, advertising or account libraries are
  included. The app has no AndroidX or other runtime libraries. The fonts
  and the C++ core inside it make no network requests.
- The book a user opens is read through the grant of the intent that
  brought it and is never changed. When the app that sends it gives a
  stream instead of a file, the book is copied to the app's cache folder
  and the copy is deleted as soon as it is open.
- The app keeps, on the device only:
  - `places.txt`, the reading place for each book: a hash of the book's
    package, and the chapter and spot in it, with no text from the book. It
    sits in the no-backup files folder, holds at most 1,000 books, and
    Settings has a button that forgets every place.
  - `bookmarks.txt`, in the same folder, the bookmarks a person adds: the
    same hash, the chapter and spot, how far into the chapter that is, and
    when it was added, with no text from the book. It holds at most 200
    bookmarks for a book and 5,000 in all. Settings has a button that
    removes them all. A damaged file is kept as `bookmarks-damaged.txt`
    until then.
  - The reader settings: theme, language, text size, line spacing, page
    width, font, view and columns.
- Android backup is off (`android:allowBackup="false"`).
- A web link in a book is handed to the user's browser only after a tap.
  Nothing a book points to is fetched by the app.

Data deletion: nothing is collected, so there is nothing to delete on a
server. Uninstalling removes the places, the bookmarks and the settings.
