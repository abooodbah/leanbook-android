# Closed test plan

Google Play requires new personal developer accounts to run a closed test
with at least 12 testers who stay opted in for 14 days in a row before the
app can be published to production. This is the plan for LeanBook. Nothing
in it has been done yet: there is no Play app, no listing and no test
track for LeanBook.

## Before the test

1. Build the release bundle in CI and sign it with the upload key. The key
   and its password are the owner's and are never kept in this repository.
2. In Play Console, create the app, fill in the store listing from the
   files in this folder, and answer the data safety and content rating
   questions with `data-safety.md` and `content-rating.md`. The listing
   also needs a privacy policy address.
3. Testing > Closed testing: create a track, upload the bundle, and add the
   testers' Google account addresses as an email list or a Google Group.
4. Send the testers the opt-in link from the track page. Each tester has to
   open it, accept, and install the app from Play.

## Testers

- At least 12 people, plus a few spare. Play counts testers who have been
  opted in for the last 14 days without a break; if that number drops
  below 12, the 14 days start over. Inviting 15 or more leaves room.
- Each needs an Android phone with Android 8 or later and Google Play.
- Ask for a mix of Android versions and phone makers, and for some readers
  of Arabic, Hebrew or Japanese books.

## What to ask testers to do

Over the 14 days, at least once:

- Open an EPUB book from the Files app, from a mail attachment and from
  the browser's downloads, and use the Open button in the app.
- Read a long book in the scrolling view and in the paged view. Turn pages
  with a swipe and with a tap near the edge.
- Use the contents, a footnote and Find, and go back after each.
- Switch themes and the interface language, change the text size, and
  rotate the phone. Check that the place stays.
- Add a bookmark in the Contents sheet, read on, and go back to it from the
  Bookmarks list.
- Close the app, open the same book again, and check that it opens where
  they stopped.
- Open a right-to-left book or a vertical Japanese book, if they have one.
- Open a book with DRM, if they have one, and check that LeanBook says it
  is protected.

Ask them to report anything that does not open, looks wrong, or is slow,
with the Android version and phone model. The app collects nothing, so
reports have to come from testers directly: an issue on GitHub, or Play's
private feedback on the testing page. Ask them never to attach a book they
bought or a private file.

## During the test

- Keep the build installed; ship fixes as new closed-test releases. A new
  release does not restart the 14 days.
- Check the Play Console pre-launch report for crashes on Google's test
  devices.
- Measure the start time on a real phone. The numbers in the README come
  from an emulator.

## After 14 days

Play Console > Dashboard shows when the requirement is met. Then apply for
production access, answer the questions about the test, and promote the
tested release.
