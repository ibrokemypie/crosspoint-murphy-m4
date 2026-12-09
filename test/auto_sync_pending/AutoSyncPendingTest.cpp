#include <gtest/gtest.h>

#include "AutoSyncPending.h"

using koautosync::PendingBook;
using koautosync::PushOutcome;

namespace {
PendingBook book(const std::string& path, float pct = 0.5f, const std::string& xpath = "/body/DocFragment[3]/body/p[2]") {
  PendingBook b;
  b.path = path;
  b.document = "0123456789abcdef0123456789abcdef";
  b.xpath = xpath;
  b.percentage = pct;
  b.spineIndex = 2;
  b.pageNumber = 4;
  b.totalPages = 9;
  return b;
}
}  // namespace

TEST(AutoSyncPending, UpsertAddsAndReplacesByPathMostRecentLast) {
  std::vector<PendingBook> list;
  koautosync::upsertPending(list, book("/a.epub", 0.1f));
  koautosync::upsertPending(list, book("/b.epub", 0.2f));
  koautosync::upsertPending(list, book("/a.epub", 0.3f));
  ASSERT_EQ(list.size(), 2u);
  EXPECT_EQ(list[0].path, "/b.epub");
  EXPECT_EQ(list[1].path, "/a.epub");
  EXPECT_FLOAT_EQ(list[1].percentage, 0.3f);
}

TEST(AutoSyncPending, UpsertDropsOldestPastTheCap) {
  std::vector<PendingBook> list;
  for (int i = 0; i < 5; ++i) koautosync::upsertPending(list, book("/" + std::to_string(i)), 3);
  ASSERT_EQ(list.size(), 3u);
  EXPECT_EQ(list.front().path, "/2");
  EXPECT_EQ(list.back().path, "/4");
}

TEST(AutoSyncPending, SerializeRoundTripsEveryFieldIncludingEscapes) {
  PendingBook b = book("/Books/Tab\there\\x.epub", 0.734512f);
  b.paragraphIndex = 17;
  b.title = "Line\nBreak";
  b.author = "A \\ B";
  const auto parsed = koautosync::parsePending(koautosync::serializePending({b, book("/other.epub")}));
  ASSERT_EQ(parsed.size(), 2u);
  const auto& p = parsed[0];
  EXPECT_EQ(p.path, b.path);
  EXPECT_EQ(p.document, b.document);
  EXPECT_EQ(p.xpath, b.xpath);
  EXPECT_NEAR(p.percentage, b.percentage, 1e-6);
  EXPECT_EQ(p.spineIndex, 2);
  EXPECT_EQ(p.pageNumber, 4);
  EXPECT_EQ(p.totalPages, 9);
  EXPECT_EQ(p.paragraphIndex, 17);
  EXPECT_EQ(p.title, "Line\nBreak");
  EXPECT_EQ(p.author, "A \\ B");
  EXPECT_EQ(parsed[1].path, "/other.epub");
}

TEST(AutoSyncPending, ParseDropsMalformedLines) {
  const std::string good = koautosync::serializePending({book("/ok.epub")});
  const std::string text = "garbage\n" + good +
                           "/p\t\t/x\t0.5\t1\t2\t3\t0\tt\ta\n"        // empty document
                           "/p\tdoc\t/x\tnan\t1\t2\t3\t0\tt\ta\n"     // percentage not finite
                           "/p\tdoc\t/x\t0.5\tone\t2\t3\t0\tt\ta\n"   // spine not a number
                           "/p\tdoc\t/x\t0.5\t1\t2\t3\t70000\tt\ta\n" // paragraph out of range
                           "/p\tdoc\t/x\t0.5\t1\t2\t3\t-1\tt\ta\n"    // paragraph negative
                           "/p\tdoc\t/x\t\t1\t2\t3\t0\tt\ta\n"        // empty percentage
                           "/p\tdoc\t/x\t0.5\t\t2\t3\t0\tt\ta\n"      // empty spine
                           "/p\tdoc\t/x\t0.5\t1\t2\t3\t0\tt\n";       // missing field
  const auto parsed = koautosync::parsePending(text);
  ASSERT_EQ(parsed.size(), 1u);
  EXPECT_EQ(parsed[0].path, "/ok.epub");
  EXPECT_TRUE(koautosync::parsePending("").empty());
}

TEST(AutoSyncPending, SpineFromXPath) {
  EXPECT_EQ(koautosync::spineFromXPath("/body/DocFragment[1]/body/p[3]/text().0"), 0);
  EXPECT_EQ(koautosync::spineFromXPath("/body/DocFragment[12]"), 11);
  EXPECT_EQ(koautosync::spineFromXPath(""), -1);
  EXPECT_EQ(koautosync::spineFromXPath("/body/p[3]"), -1);
  EXPECT_EQ(koautosync::spineFromXPath("/body/DocFragment[]"), -1);
  EXPECT_EQ(koautosync::spineFromXPath("/body/DocFragment[0]"), -1);
  EXPECT_EQ(koautosync::spineFromXPath("/body/DocFragment[x]"), -1);
  EXPECT_EQ(koautosync::spineFromXPath("/body/DocFragment[4"), -1);
}

TEST(AutoSyncPending, PushesWhenServerHasNoRecord) {
  EXPECT_TRUE(koautosync::shouldPushPending(book("/a"), false, "", 0.0f));
}

TEST(AutoSyncPending, ChapterFromXPathDecidesBeforePercentage) {
  // Local in chapter 3 (DocFragment[3]), remote in chapter 2 with a higher percentage
  // (another device's layout): local is ahead by chapter.
  EXPECT_TRUE(koautosync::shouldPushPending(book("/a", 0.30f), true, "/body/DocFragment[2]/body/p[9]", 0.40f));
  // Remote in a later chapter: never pulled back.
  EXPECT_FALSE(koautosync::shouldPushPending(book("/a", 0.60f), true, "/body/DocFragment[5]/body/p[1]", 0.50f));
}

TEST(AutoSyncPending, SameChapterFallsBackToPercentage) {
  EXPECT_TRUE(koautosync::shouldPushPending(book("/a", 0.31f), true, "/body/DocFragment[3]/body/p[1]", 0.30f));
  EXPECT_FALSE(koautosync::shouldPushPending(book("/a", 0.30f), true, "/body/DocFragment[3]/body/p[1]", 0.31f));
  // Equal (within the comparison's epsilon): nothing to send.
  EXPECT_FALSE(koautosync::shouldPushPending(book("/a", 0.30f), true, "/body/DocFragment[3]/body/p[1]", 0.3005f));
  // Remote XPath without a chapter: percentage alone.
  EXPECT_TRUE(koautosync::shouldPushPending(book("/a", 0.50f), true, "", 0.20f));
}

TEST(AutoSyncPending, DrainRemovesPushedAndSkippedKeepsFailed) {
  std::vector<PendingBook> list = {book("/pushed"), book("/failed"), book("/skipped")};
  const auto result = koautosync::drainPending(
      list, [] { return false; },
      [](const PendingBook& b) {
        if (b.path == "/pushed") return PushOutcome::Pushed;
        if (b.path == "/failed") return PushOutcome::Failed;
        return PushOutcome::Skipped;
      });
  EXPECT_EQ(result.pushed, 1u);
  EXPECT_EQ(result.skipped, 1u);
  EXPECT_EQ(result.failed, 1u);
  EXPECT_EQ(result.notReached, 0u);
  ASSERT_EQ(list.size(), 1u);
  EXPECT_EQ(list[0].path, "/failed");
}

TEST(AutoSyncPending, DrainStopsAtDeadlineAndLeavesTheRest) {
  std::vector<PendingBook> list = {book("/1"), book("/2"), book("/3"), book("/4")};
  int calls = 0;
  const auto result = koautosync::drainPending(
      list, [&calls] { return calls >= 2; },
      [&calls](const PendingBook&) {
        ++calls;
        return PushOutcome::Pushed;
      });
  EXPECT_EQ(result.pushed, 2u);
  EXPECT_EQ(result.notReached, 2u);
  ASSERT_EQ(list.size(), 2u);
  EXPECT_EQ(list[0].path, "/3");
  EXPECT_EQ(list[1].path, "/4");
}

TEST(AutoSyncPending, DrainOfExpiredDeadlineTouchesNothing) {
  std::vector<PendingBook> list = {book("/1")};
  bool pushed = false;
  const auto result = koautosync::drainPending(
      list, [] { return true; },
      [&pushed](const PendingBook&) {
        pushed = true;
        return PushOutcome::Pushed;
      });
  EXPECT_FALSE(pushed);
  EXPECT_EQ(result.notReached, 1u);
  EXPECT_EQ(list.size(), 1u);
}

TEST(AutoSyncPending, SameXPathIsTheSamePlaceWhateverThePercentages) {
  // m4-serial-v4.log: one XPath read 3.03% on a part-built chapter and 2.88% once built.
  const std::string xp = "/body/DocFragment[8]/body/div[1]/p[29]/text()[1].107";
  EXPECT_EQ(koautosync::compareKoPositions(xp, 0.030290f, xp, 0.028832f), ProgressComparison::Synchronized);
  EXPECT_FALSE(koautosync::shouldPushPending(book("/a", 0.030290f, xp), true, xp, 0.028832f));
  EXPECT_FALSE(koautosync::probeFoundRemoteAhead(xp, 0.028832f, true, xp, 0.030290f));
}

TEST(AutoSyncPending, EmptyXPathsAreNotTheSamePlace) {
  EXPECT_EQ(koautosync::compareKoPositions("", 0.2f, "", 0.5f), ProgressComparison::RemoteAhead);
}

TEST(AutoSyncPending, ProbeHandsOverOnlyWhenServerAhead) {
  const std::string local = "/body/DocFragment[3]/body/p[2]";
  EXPECT_FALSE(koautosync::probeFoundRemoteAhead(local, 0.3f, false, "", 0.0f));  // no record
  EXPECT_TRUE(koautosync::probeFoundRemoteAhead(local, 0.3f, true, "/body/DocFragment[4]/body/p[1]", 0.2f));
  EXPECT_FALSE(koautosync::probeFoundRemoteAhead(local, 0.3f, true, "/body/DocFragment[2]/body/p[9]", 0.4f));
  EXPECT_TRUE(koautosync::probeFoundRemoteAhead(local, 0.30f, true, "/body/DocFragment[3]/body/p[9]", 0.32f));
}
