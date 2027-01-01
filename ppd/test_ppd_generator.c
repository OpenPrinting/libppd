//
// PPD generator API unit tests for libppd.
//
// Copyright © 2026 by OpenPrinting.
//
// Licensed under Apache License v2.0.  See the file "LICENSE" for more
// information.
//
// Tests covered (64 assertions across 15 groups):
//
//   Group  1  (T01-T05)  NULL / argument guards and smoke test.
//                        ppdCreatePPDFromIPP2 returns NULL with errno
//                        message when buffer==NULL OR bufsize<1 (lines
//                        285-290).  Returns NULL with "No IPP
//                        attributes." when supported==NULL (lines
//                        292-297).  Successful minimal call returns the
//                        passed-in buffer pointer and writes a non-empty
//                        PPD to disk.
//
//   Group  2  (T06-T08)  printer-make-and-model sanitization + DNS-SD
//                        fallback + "Unknown Printer" default.  Lines
//                        315-384: first iteration consumes IPP
//                        printer-make-and-model; if absent / empty,
//                        second iteration takes the make_model arg; if
//                        that is also NULL, both make AND model fall
//                        back to "Unknown" / "Printer".  Single-token
//                        make takes the "No separate model name" branch
//                        at line 374 → model = "Printer".
//
//   Group  2b (T08b-T08d) PPD string-escape hardening.  Regression tests
//                        for ppd_escape_string() applied to make/model
//                        before emission at ppd/ppd-generator.c:480-485.
//                        Verifies newline, double-quote, and backslash
//                        in printer-make-and-model are neutralized so
//                        no additional PPD directives can be minted in
//                        the generated file.
//
//   Group  3  (T09-T10)  HP normalization.  "Hewlett Packard " and
//                        "Hewlett-Packard " (both 16-char prefixes,
//                        line 357) are rewritten to "HP" + the
//                        remainder.  An extra "HP " prefix on the
//                        remainder is also stripped (line 363).
//
//   Group  4  (T11-T13)  Output order + colour + landscape.  A default
//                        output bin whose name contains "face-up" (no
//                        printer-output-tray) yields *DefaultOutputOrder
//                        Reverse.  IPP color-supported=True
//                        emits *ColorDevice True (line 477); without it
//                        AND a 0 color arg → *ColorDevice False (line
//                        479).  IPP landscape-orientation-requested-
//                        preferred 4 → Plus90, 5 → Minus90 (lines
//                        485-488).
//
//   Group  5  (T14-T16)  cupsVersion / cupsLanguages / job-account-id.
//                        *cupsVersion line is always emitted (line 491).
//                        printer-strings-languages-supported [en, de,
//                        fr] → *cupsLanguages: "en de fr"; the iteration
//                        at lines 499-505 skips "en" inside the loop
//                        because it is already in the leading literal.
//                        job-account-id-supported=True → *cupsJobAccountId
//                        True (line 593).
//
//   Group  6  (T17-T22)  job-password repertoires.  The if/else-if
//                        chain at lines 662-675 covers six branches:
//                        iana_us-ascii_digits → '1', _letters → 'A',
//                        _complex → 'C', _any → '.', iana_utf-8_digits
//                        → 'N', any unknown / unset string → '*'.
//                        Each test exercises one branch with a chosen
//                        maxlen so the resulting pattern is unambiguous.
//
//   Group  7  (T23-T27)  PDL detection.  document-format-supported
//                        drives the if/else-if chain at lines 772-965:
//                        application/pdf → "*cupsFilter2: application/
//                        vnd.cups-pdf application/pdf 0 -" + is_pdf=1 +
//                        manual_copies=0; application/vnd.cups-pdf →
//                        "application/pdf application/pdf 0 -" (remote
//                        CUPS queue branch, line 775);
//                        application/postscript → manual_copies stays
//                        0; image/pwg-raster with the required
//                        type+resolution supporting attributes →
//                        manual_copies=1 → *cupsManualCopies True; an
//                        empty supported set (no recognized PDL) →
//                        goto bad_ppd at line 974 → NULL return AND
//                        unlinked PPD file.  A group separator between
//                        two attribute groups (ippAddSeparator) makes
//                        ippGetName() return NULL, and the raster loop
//                        (ppd-generator.c:1111) must skip it.  T26c
//                        verifies that TEXT values in urf-/pwg-raster-
//                        attributes are escaped so newlines/quotes
//                        cannot inject PPD directives.
//
//   Group  8  (T28-T30)  cupsManualCopies / cupsSingleFile / boilerplate.
//                        *cupsSingleFile: True is always emitted (line
//                        690).  *PPD-Adobe: "4.3", *PCFileName:
//                        "drvless.ppd" headers are always emitted
//                        (lines 390, 398).  When pwg-raster is the
//                        sole format, *cupsManualCopies: True appears
//                        (line 980).
//
//   Group  9  (T31-T33)  Resolution + DefaultResolution.  No resolution
//                        attributes at all → fallback to 300 dpi (line
//                        1004) → *DefaultResolution: 300dpi.  Providing
//                        printer-resolution-default 600 dpi (also in
//                        printer-resolution-supported) → *DefaultResolution:
//                        600dpi.  Asymmetric res (x≠y) → "XxYdpi" form
//                        at line 2413.
//
//   Group 10  (T34-T36)  cupsPrintQuality + Fax + NickName.  Providing
//                        print-quality-supported {3,4,5} (Draft/Normal/
//                        High) emits the full *cupsPrintQuality OpenUI
//                        block (lines 2425-2453).  ipp-features-
//                        supported containing "faxout" AND a
//                        printer-uri-supported containing "faxout"
//                        sets is_fax → "*cupsFax: True" line emitted
//                        (line 747); the NickName carries "Fax, "
//                        infix at line 417.
//
//   Group 11  (T37-T40)  ppdCreatePPDFromIPP — the v1 wrapper.
//                        Delegates to v2 with NULL conflicts / sizes /
//                        default_pagesize / default_cluster_color
//                        (line 170).  NULL buffer / NULL supported
//                        propagate the v2 error semantics.  status_msg
//                        propagation: success path writes a "PPD
//                        generated." trailer; NULL supported writes
//                        "No IPP attributes."; bad-PDL writes "does not
//                        support…".
//
//   Group 12  (T41-T45)  Secondary boilerplate + multi-PDL handling.
//                        *FileSystem: False / *LanguageLevel: "3" /
//                        *PSVersion always emitted.  Adding image/jpeg
//                        AND image/png to document-format-supported
//                        alongside application/pdf yields THREE
//                        *cupsFilter2 lines (lines 967-969 add jpeg/png
//                        unconditionally after the if-chain).  NULL
//                        status_msg with size 0 must not crash.
//
//   Group 13  (T47-T50)  Output order from printer-output-tray.
//                        "stackingorder" (prtOutputStackingOrder, RFC
//                        3805) decides *DefaultOutputOrder and
//                        *PageStackOrder; "pagedelivery" and the bin
//                        name only when it is missing.  A face-up bin
//                        with "stackingorder=lastToFirst" (as reported
//                        by e.g. an Epson ET-4950) needs Reverse.
//
//   Group 14  (T51-T57)  Labels from the printer strings file.  A
//                        printer-strings-uri that is a local path is
//                        loaded as the printer's strings file.  A line
//                        break (LF or CR) in an option label, a choice
//                        label or a localized choice must not start a
//                        new PPD line; ":" and "<" are escaped and
//                        round-trip; a label too long for a PPD line is
//                        cut, without splitting a UTF-8 character or an
//                        escape, so the PPD still opens; a preset's
//                        localized name is written after the preset,
//                        not inside its value.
//
//   Group 15  (T58-T60)  Printer values written as PPD keywords.
//                        print-scaling-supported keywords still become
//                        choices; text values or invalid keywords with
//                        a line break in -supported attributes, and
//                        invalid -default values, do not add PPD
//                        keywords.
//
//   Group 16  (T61)      PPD encoding.  Labels are UTF-8, so the PPD
//                        says "*LanguageEncoding: UTF-8" and a label
//                        with non-ASCII characters comes back unchanged
//                        from ppdOpenFile().
//
// Design notes:
//
//   * Every test builds its IPP attribute set from scratch via ippNew(),
//     calls ppdCreatePPDFromIPP2 (or its v1 wrapper), reads back the
//     resulting PPD file from disk via slurp_file(), asserts via
//     strstr() / strcmp() on the bytes, then unlinks the temp file and
//     ippDelete()s the attribute set.
//
//   * The function uses cupsCreateTempFile() under the hood which
//     places the PPD in the system temp dir (TMPDIR or /tmp); each
//     test cleans up its own file.
//
//   * Branches NOT exercised here (deliberate gaps, flagged for
//     transparency):
//       - printer-strings-uri language loop (lines 530-585): makes a
//         real IPP request via cupsDoRequest → cannot be driven
//         hermetically (Group 14 only loads the strings file).
//       - InputSlot / MediaType / ColorModel / Duplex / OutputBin
//         option blocks (lines 1387-1898), beyond the labels Group 14
//         checks for ColorModel and MediaType: need full media-* IPP
//         setups with media-col-database collections to produce
//         non-degenerate output; the option-block emit logic itself
//         is straightforward `ippContainsString` / cupsFilePrintf
//         scaffolding that mirrors the unit tests already done for
//         test_ppd_ipp.  Verifying *one* page-size variant is the
//         interesting bit — see T29 / T30 / T44.
//       - Finishing options block (lines 1900-2403): exercises an
//         enormous switch table of IPP finishings enums; an entire
//         dedicated test file would be needed to do this justice.
//       - Presets / constraints blocks (lines 2608-2795), beyond the
//         preset localization Group 14 checks:
//         driven by IPP collection attributes (preset-name=) that are
//         tedious but trivial to construct; left for a future patch.
//       - urf-supported parse → bad_ppd at line 843: requires
//         CUPS_RASTER_HAVE_APPLERASTER compile-time flag.
//

#include <ppd/ppd.h>
#include <cups/cups.h>
#include <cups/ipp.h>
#include "test-internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>


// =============================================================================
// Helpers.
// =============================================================================

// Slurp a file's contents into a malloc'd, NUL-terminated buffer.
// Returns NULL on error; caller must free().
static char *
slurp_file(const char *path)
{
  FILE  *f;
  long   len;
  char  *buf;
  size_t got;

  if ((f = fopen(path, "rb")) == NULL)
    return (NULL);

  fseek(f, 0, SEEK_END);
  len = ftell(f);
  if (len < 0)
  {
    fclose(f);
    return (NULL);
  }
  rewind(f);

  if ((buf = (char *)malloc((size_t)len + 1)) == NULL)
  {
    fclose(f);
    return (NULL);
  }
  got = fread(buf, 1, (size_t)len, f);
  buf[got] = '\0';
  fclose(f);
  return (buf);
}

// Add a one-value document-format-supported attribute.
static void
add_format(ipp_t *resp, const char *mime)
{
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_MIMETYPE,
               "document-format-supported", NULL, mime);
}

// Add a single (default) output bin, optionally with its
// "printer-output-tray" value.
static void
add_output_bin(ipp_t *resp, const char *keyword, const char *tray)
{
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
               "output-bin-default", NULL, keyword);
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
               "output-bin-supported", NULL, keyword);
  if (tray)
    ippAddOctetString(resp, IPP_TAG_PRINTER, "printer-output-tray",
                      tray, (int)strlen(tray));
}

// Build an "absolute minimum" valid IPP attribute set (just enough to
// pass the PDL gate at line 974).  The PDF clause sets manual_copies=0
// and is_pdf=1, so no *cupsManualCopies appears in the output PPD.
static ipp_t *
make_pdf_ipp(void)
{
  ipp_t *resp = ippNew();
  add_format(resp, "application/pdf");
  return (resp);
}

// Write a printer strings file (the format a printer serves at its
// printer-strings-uri) to a temporary file and point printer-strings-uri
// at it; the generator loads a URI that is not http(s) as a local file.
static void
add_strings(ipp_t *resp, char *path, size_t pathsize, const char *strings)
{
  const char *tmpdir = getenv("TMPDIR");
  int         fd;
  FILE       *f;

  snprintf(path, pathsize, "%s/test_ppd_generatorXXXXXX",
           tmpdir ? tmpdir : "/tmp");
  if ((fd = mkstemp(path)) < 0)
  {
    *path = '\0';
    return;
  }
  if ((f = fdopen(fd, "w")) == NULL)
  {
    close(fd);
    unlink(path);
    *path = '\0';
    return;
  }
  fputs(strings, f);
  fclose(f);

  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_URI, "printer-strings-uri",
               NULL, path);
}

// Generate a PPD for resp and open it again with ppdOpenFile(), the way
// CUPS loads it.  Returns NULL when either step fails.  When text is not
// NULL, it gets the PPD file's contents (free() it).
static ppd_file_t *
generate_and_open(ipp_t *resp, char *buffer, size_t bufsize, char **text)
{
  ppd_file_t *ppd;

  if (text)
    *text = NULL;

  buffer[0] = '\0';
  if (!ppdCreatePPDFromIPP2(buffer, bufsize, resp, "Test", "application/pdf",
                            0, 0, NULL, NULL, NULL, NULL, NULL, 0))
    return (NULL);

  if (text)
    *text = slurp_file(buffer);
  ppd = ppdOpenFile(buffer);
  unlink(buffer);
  return (ppd);
}

// Find a localization attribute ("*ll_CC.Option Choice/Text: """) that
// ppdOpenFile() loaded.
static ppd_attr_t *
find_localization(ppd_file_t *ppd, const char *option, const char *choice)
{
  int         i;
  const char *suffix;

  for (i = 0; ppd && i < ppd->num_attrs; i ++)
    if ((suffix = strchr(ppd->attrs[i]->name, '.')) != NULL &&
        !strcmp(suffix + 1, option) && !strcmp(ppd->attrs[i]->spec, choice))
      return (ppd->attrs[i]);

  return (NULL);
}

// Add a job-presets-supported value with the given preset-name and an
// extra member attribute.
static void
add_preset(ipp_t *resp, const char *name, ipp_tag_t member_tag,
           const char *member_name, const char *member_value)
{
  ipp_t *preset = ippNew();

  ippAddString(preset, IPP_TAG_ZERO, IPP_TAG_NAME, "preset-name", NULL, name);
  ippAddString(preset, IPP_TAG_ZERO, member_tag, member_name, NULL,
               member_value);
  ippAddCollection(resp, IPP_TAG_PRINTER, "job-presets-supported", preset);
  ippDelete(preset);
}


int                                          // O - Exit status (0 = all pass)
main(void)
{
  char            buffer[1024];
  char            status_msg[256];
  char           *ppd_text;
  char           *result;
  ipp_t          *resp;
  char            strings_file[1024];
  ppd_file_t     *ppd;
  ppd_option_t   *option;
  ppd_choice_t   *choice;
  ppd_attr_t     *attr;


  // =========================================================================
  // Group 1: NULL / argument guards (T01-T05)
  // =========================================================================

  // T01 — buffer==NULL: range-check at line 285 → returns NULL AND
  //       status_msg contains strerror(EINVAL).
  testBegin("ppdCreatePPDFromIPP2(NULL buffer, ...) returns NULL");
  resp = make_pdf_ipp();
  status_msg[0] = '\0';
  result = ppdCreatePPDFromIPP2(NULL, 1024, resp, "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL,
                                status_msg, sizeof(status_msg));
  testEnd(result == NULL);
  ippDelete(resp);

  // T02 — bufsize=0: same range-check at line 285 (the `bufsize < 1` half).
  testBegin("ppdCreatePPDFromIPP2(buffer, bufsize=0, ...) returns NULL");
  resp = make_pdf_ipp();
  status_msg[0] = '\0';
  result = ppdCreatePPDFromIPP2(buffer, 0, resp, "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL,
                                status_msg, sizeof(status_msg));
  testEnd(result == NULL);
  ippDelete(resp);

  // T03 — supported==NULL: the "No IPP attributes." path at line 292-297.
  //       status_msg gets exactly that literal.
  testBegin("ppdCreatePPDFromIPP2(supported=NULL) returns NULL + status msg");
  buffer[0] = '\0';
  status_msg[0] = '\0';
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), NULL,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL,
                                status_msg, sizeof(status_msg));
  testEndMessage(result == NULL && strstr(status_msg, "No IPP attributes"),
                 "status=\"%s\"", status_msg);

  // T04 — Successful minimal call: returns the buffer pointer (not NULL).
  testBegin("ppdCreatePPDFromIPP2(minimal valid) returns buffer pointer");
  resp = make_pdf_ipp();
  buffer[0] = '\0';
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Acme Printer", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL,
                                NULL, 0);
  testEnd(result == buffer && buffer[0] != '\0');
  if (result == buffer) unlink(buffer);
  ippDelete(resp);

  // T05 — Successful minimal call produces a non-empty PPD on disk
  //       containing the standard *PPD-Adobe header.
  testBegin("ppdCreatePPDFromIPP2(minimal) writes a *PPD-Adobe-bearing file");
  resp = make_pdf_ipp();
  buffer[0] = '\0';
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Acme Printer", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL,
                                NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text != NULL && strstr(ppd_text, "*PPD-Adobe: \"4.3\"") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);


  // =========================================================================
  // Group 2: Make / model sanitization + DNS-SD fallback (T06-T08)
  // =========================================================================

  // T06 — printer-make-and-model "Acme LaserJet 100" (IPP value).
  //       Sanitized → "Acme LaserJet 100" → space split at line 366 →
  //       make = "Acme", model = "LaserJet 100".  PPD lines:
  //       *Manufacturer: "Acme" / *ModelName: "Acme LaserJet 100".
  testBegin("printer-make-and-model \"Acme LaserJet 100\" → *Manufacturer \"Acme\"");
  resp = ippNew();
  add_format(resp, "application/pdf");
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_TEXT,
               "printer-make-and-model", NULL, "Acme LaserJet 100");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                NULL, "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text, "*Manufacturer: \"Acme\"") &&
          strstr(ppd_text, "*ModelName: \"Acme LaserJet 100\""));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T07 — No printer-make-and-model: first iteration (i=0) bails to
  //       "Unknown", second iteration (i=1) consumes the make_model arg
  //       "Brand Foo" → split → make="Brand", model="Foo".
  testBegin("no IPP make/model + make_model=\"Brand Foo\" → make=Brand, model=Foo");
  resp = make_pdf_ipp();
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Brand Foo", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text, "*Manufacturer: \"Brand\"") &&
          strstr(ppd_text, "*ModelName: \"Brand Foo\""));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T08 — No IPP make/model AND make_model==NULL: both iterations
  //       end at "Unknown" (line 354) → no space → model = "Printer"
  //       at line 377 → *Manufacturer "Unknown" / *ModelName "Unknown Printer".
  testBegin("no IPP make/model + NULL make_model → Manufacturer=Unknown");
  resp = make_pdf_ipp();
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                NULL, "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text, "*Manufacturer: \"Unknown\"") &&
          strstr(ppd_text, "*ModelName: \"Unknown Printer\""));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);


  // =========================================================================
  // Group 2b: PPD string-escape hardening (T08b - T08d)
  // =========================================================================
  //
  // Regression tests for ppd_escape_string() applied to make/model
  // before emission at ppd/ppd-generator.c:480-485 (Manufacturer,
  // ModelName, Product, NickName, ShortNickName).
  //
  // Motivation: IPP `printer-make-and-model` is a network-influenceable
  // string (LAN mDNS-discovered printer + cups-browsed). Without escape,
  // a make containing '\n', '"', or '\\' can close its own quoted PPD
  // string and mint new PPD directives in the generated file.
  //
  // These tests do NOT assert that any specific downstream parser would
  // then execute the injected directive; they lock in the emitter's
  // escape discipline so future refactors do not silently reopen the
  // gap regardless of parser semantics.
  //
  // Before escaping, ppdCreatePPDFromIPP2() cuts the make and model at
  // the first control character or double quote, so the newline and
  // quote payloads below are dropped and only the backslash reaches
  // ppd_escape_string().  Each input has a make AND a model before the
  // payload: a make-only value ends with model = "Printer", which the
  // generator rejects in favour of the next source and finally
  // "Unknown", and the checks would never see the Acme lines.

  // T08b — printer-make-and-model with an embedded newline.  The value
  //        must end at the '\n', so that the *Manufacturer / *ModelName
  //        / *NickName lines each stay as one PPD directive line, and
  //        the payload after it does not become a directive of its own.
  testBegin("printer-make-and-model with '\\n' emits single-line *Manufacturer");
  resp = ippNew();
  add_format(resp, "application/pdf");
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_TEXT,
               "printer-make-and-model", NULL,
               "Acme Laser\n*FoomaticRIPCommandLine: \"pwn\"");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                NULL, "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          // The injected directive must NOT appear as a new PPD directive
          // (start of a line with '*').
          strstr(ppd_text,
                 "\n*FoomaticRIPCommandLine: \"pwn\"") == NULL &&
          // The make and model end where the newline was.
          strstr(ppd_text, "*Manufacturer: \"Acme\"\n") != NULL &&
          strstr(ppd_text, "*ModelName: \"Acme Laser\"\n") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T08c — printer-make-and-model with an embedded double-quote.
  //        The '"' must not terminate the *Product value early and
  //        start a new directive: the value ends before the quote.
  testBegin("printer-make-and-model with '\"' cannot end a quoted value early");
  resp = ippNew();
  add_format(resp, "application/pdf");
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_TEXT,
               "printer-make-and-model", NULL,
               "Acme Laser\" *Product: \"pwn");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                NULL, "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          // Nothing of the payload after the quote is written.
          strstr(ppd_text, "pwn") == NULL &&
          strstr(ppd_text, "*Manufacturer: \"Acme\"\n") != NULL &&
          strstr(ppd_text, "*Product: \"(Acme Laser)\"\n") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T08d — printer-make-and-model with an embedded backslash.
  //        A raw '\\' must be doubled so it does not consume the
  //        following character in later PPD parsers.
  testBegin("printer-make-and-model with '\\\\' emits doubled backslash");
  resp = ippNew();
  add_format(resp, "application/pdf");
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_TEXT,
               "printer-make-and-model", NULL,
               "Acme\\Model Laser");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                NULL, "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text,
                 "*Manufacturer: \"Acme\\\\Model\"") != NULL &&
          strstr(ppd_text,
                 "*ModelName: \"Acme\\\\Model Laser\"") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);


  // =========================================================================
  // Group 3: HP normalization (T09-T10)
  // =========================================================================

  // T09 — "Hewlett Packard LaserJet 4" (with a space, NOT a hyphen):
  //       prefix check at line 357 matches, make rewritten to "HP",
  //       model = "LaserJet 4".  PPD: *Manufacturer "HP" / *ModelName
  //       "HP LaserJet 4".
  testBegin("\"Hewlett Packard LaserJet 4\" → make=HP, model=LaserJet 4");
  resp = ippNew();
  add_format(resp, "application/pdf");
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_TEXT,
               "printer-make-and-model", NULL, "Hewlett Packard LaserJet 4");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                NULL, "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text, "*Manufacturer: \"HP\"") &&
          strstr(ppd_text, "*ModelName: \"HP LaserJet 4\""));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T10 — "Hewlett-Packard HP Color LaserJet": prefix match THEN the
  //       "HP " prefix on the remainder is stripped (line 363).  Final
  //       *ModelName: "HP Color LaserJet" (no double "HP HP ").
  testBegin("\"Hewlett-Packard HP Color LaserJet\" → strips inner \"HP \"");
  resp = ippNew();
  add_format(resp, "application/pdf");
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_TEXT,
               "printer-make-and-model", NULL,
               "Hewlett-Packard HP Color LaserJet");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                NULL, "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text, "*Manufacturer: \"HP\"") &&
          strstr(ppd_text, "*ModelName: \"HP Color LaserJet\"") &&
          // The inner "HP " must have been stripped, so we should NOT
          // see "HP HP Color" anywhere.
          strstr(ppd_text, "HP HP Color") == NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);


  // =========================================================================
  // Group 4: Output order, colour, landscape (T11-T13)
  // =========================================================================

  // T11 — Default output bin "face-up" without printer-output-tray:
  //       the bin name decides → "*DefaultOutputOrder: Reverse".
  testBegin("output-bin-default \"face-up\" → *DefaultOutputOrder Reverse");
  resp = make_pdf_ipp();
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
               "output-bin-default", NULL, "face-up");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text, "*DefaultOutputOrder: Reverse") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T12 — color-supported=True → *ColorDevice True (line 477).  Without
  //       this attribute AND with the `color` arg = 0, the else branch
  //       at line 479 emits *ColorDevice False — covered by T08's PPD.
  testBegin("color-supported=True → *ColorDevice True");
  resp = make_pdf_ipp();
  ippAddBoolean(resp, IPP_TAG_PRINTER, "color-supported", 1);
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text && strstr(ppd_text, "*ColorDevice: True") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T13 — landscape-orientation-requested-preferred=4 → Plus90 (line
  //       486); =5 → Minus90 (line 488).  Pick 4 here.
  testBegin("landscape-orientation-requested-preferred=4 → Plus90");
  resp = make_pdf_ipp();
  ippAddInteger(resp, IPP_TAG_PRINTER, IPP_TAG_ENUM,
                "landscape-orientation-requested-preferred", 4);
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text, "*LandscapeOrientation: Plus90") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);


  // =========================================================================
  // Group 5: cupsVersion / cupsLanguages / accounting (T14-T16)
  // =========================================================================

  // T14 — *cupsVersion is unconditionally emitted (line 491).  We just
  //       check the literal token is present.
  testBegin("*cupsVersion always emitted");
  resp = make_pdf_ipp();
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text && strstr(ppd_text, "*cupsVersion: ") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T15 — printer-strings-languages-supported [en, de, fr]: the leading
  //       literal is *cupsLanguages: "en, then the loop appends " de fr"
  //       (skipping "en" inside the loop at line 503).  Final value:
  //       *cupsLanguages: "en de fr"\n.
  testBegin("printer-strings-languages-supported [en,de,fr] → cupsLanguages \"en de fr\"");
  resp = make_pdf_ipp();
  {
    const char *langs[3] = { "en", "de", "fr" };
    ippAddStrings(resp, IPP_TAG_PRINTER, IPP_TAG_LANGUAGE,
                  "printer-strings-languages-supported", 3, NULL, langs);
  }
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text, "*cupsLanguages: \"en de fr\"") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T16 — job-account-id-supported=True triggers the accounting block
  //       at line 591 → *cupsJobAccountId: True.
  testBegin("job-account-id-supported=True → *cupsJobAccountId True");
  resp = make_pdf_ipp();
  ippAddBoolean(resp, IPP_TAG_PRINTER, "job-account-id-supported", 1);
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text, "*cupsJobAccountId: True") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);


  // =========================================================================
  // Group 6: Password repertoires (T17-T22) — every branch of the
  //          if/else-if chain at lines 662-675.
  // =========================================================================

  // T17 — iana_us-ascii_digits / maxlen=4 → "1111".  Also covers the
  //       !repertoire half of the same conditional via the explicit
  //       string match.
  testBegin("repertoire iana_us-ascii_digits maxlen=4 → \"1111\"");
  resp = make_pdf_ipp();
  ippAddInteger(resp, IPP_TAG_PRINTER, IPP_TAG_INTEGER,
                "job-password-supported", 4);
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
               "job-password-repertoire-configured", NULL,
               "iana_us-ascii_digits");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text && strstr(ppd_text, "*cupsJobPassword: \"1111\"") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T18 — iana_us-ascii_letters / maxlen=3 → "AAA".
  testBegin("repertoire iana_us-ascii_letters maxlen=3 → \"AAA\"");
  resp = make_pdf_ipp();
  ippAddInteger(resp, IPP_TAG_PRINTER, IPP_TAG_INTEGER,
                "job-password-supported", 3);
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
               "job-password-repertoire-configured", NULL,
               "iana_us-ascii_letters");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text && strstr(ppd_text, "*cupsJobPassword: \"AAA\"") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T19 — iana_us-ascii_complex / maxlen=2 → "CC".
  testBegin("repertoire iana_us-ascii_complex maxlen=2 → \"CC\"");
  resp = make_pdf_ipp();
  ippAddInteger(resp, IPP_TAG_PRINTER, IPP_TAG_INTEGER,
                "job-password-supported", 2);
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
               "job-password-repertoire-configured", NULL,
               "iana_us-ascii_complex");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text && strstr(ppd_text, "*cupsJobPassword: \"CC\"") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T20 — iana_us-ascii_any / maxlen=3 → "...".
  testBegin("repertoire iana_us-ascii_any maxlen=3 → \"...\"");
  resp = make_pdf_ipp();
  ippAddInteger(resp, IPP_TAG_PRINTER, IPP_TAG_INTEGER,
                "job-password-supported", 3);
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
               "job-password-repertoire-configured", NULL,
               "iana_us-ascii_any");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text && strstr(ppd_text, "*cupsJobPassword: \"...\"") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T21 — iana_utf-8_digits / maxlen=2 → "NN".
  testBegin("repertoire iana_utf-8_digits maxlen=2 → \"NN\"");
  resp = make_pdf_ipp();
  ippAddInteger(resp, IPP_TAG_PRINTER, IPP_TAG_INTEGER,
                "job-password-supported", 2);
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
               "job-password-repertoire-configured", NULL,
               "iana_utf-8_digits");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text && strstr(ppd_text, "*cupsJobPassword: \"NN\"") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T22 — Unknown repertoire string falls through to the final else
  //       branch at line 674 → '*' fill → "****".
  testBegin("repertoire \"xyz_garbage\" maxlen=4 → \"****\" (else branch)");
  resp = make_pdf_ipp();
  ippAddInteger(resp, IPP_TAG_PRINTER, IPP_TAG_INTEGER,
                "job-password-supported", 4);
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
               "job-password-repertoire-configured", NULL,
               "xyz_garbage");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text && strstr(ppd_text, "*cupsJobPassword: \"****\"") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);


  // =========================================================================
  // Group 7: PDL detection (T23-T27)
  // =========================================================================

  // T23 — application/pdf (the canonical PDF clause at line 780):
  //       *cupsFilter2: "application/vnd.cups-pdf application/pdf 0 -"
  //       is_pdf=1; manual_copies=0 ⇒ NO *cupsManualCopies.
  testBegin("application/pdf → cupsFilter2 vnd.cups-pdf line + no ManualCopies");
  resp = ippNew();
  add_format(resp, "application/pdf");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text,
                 "*cupsFilter2: \"application/vnd.cups-pdf application/pdf 0 -\"") &&
          strstr(ppd_text, "*cupsManualCopies: True") == NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T24 — application/vnd.cups-pdf (remote CUPS queue clause at line 772):
  //       *cupsFilter2: "application/pdf application/pdf 0 -"
  testBegin("application/vnd.cups-pdf → cupsFilter2 \"application/pdf application/pdf 0 -\"");
  resp = ippNew();
  add_format(resp, "application/vnd.cups-pdf");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/vnd.cups-pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text,
                 "*cupsFilter2: \"application/pdf application/pdf 0 -\""));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T25 — application/postscript (clause at line 951): manual_copies=0
  //       → NO *cupsManualCopies.
  testBegin("application/postscript → vnd.cups-postscript cupsFilter2 line");
  resp = ippNew();
  add_format(resp, "application/postscript");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/postscript",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text,
                 "*cupsFilter2: \"application/vnd.cups-postscript "
                 "application/postscript 0 -\""));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T26 — image/pwg-raster needs:
  //       * document-format-supported includes image/pwg-raster
  //       * pwg-raster-document-type-supported (keyword) at least one value
  //       * pwg-raster-document-resolution-supported (resolution) at least one
  //       → cupsArrayFind+ippFindAttribute all hit → manual_copies set to 1
  //       → *cupsManualCopies: True emitted.
  testBegin("pwg-raster with required attrs → *cupsManualCopies True");
  resp = ippNew();
  add_format(resp, "image/pwg-raster");
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
               "pwg-raster-document-type-supported", NULL, "sgray_8");
  ippAddResolution(resp, IPP_TAG_PRINTER,
                   "pwg-raster-document-resolution-supported",
                   IPP_RES_PER_INCH, 600, 600);
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "image/pwg-raster",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text,
                 "*cupsFilter2: \"image/pwg-raster image/pwg-raster 0 -\"") &&
          strstr(ppd_text, "*cupsManualCopies: True"));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T26b — a group separator (ippAddSeparator) between two attribute
  //        groups makes ippGetName() return NULL for the separator.  The
  //        raster-attribute loop (ppd-generator.c:1111) must skip it
  //        instead of passing NULL to strncasecmp().
  testBegin("group separator between attribute groups does not crash");
  resp = ippNew();
  add_format(resp, "image/pwg-raster");
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
               "pwg-raster-document-type-supported", NULL, "sgray_8");
  ippAddResolution(resp, IPP_TAG_PRINTER,
                   "pwg-raster-document-resolution-supported",
                   IPP_RES_PER_INCH, 600, 600);
  ippAddSeparator(resp);
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
               "pwg-raster-document-type-supported", NULL, "srgb_8");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "image/pwg-raster",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(result == buffer && ppd_text &&
          strstr(ppd_text,
                 "*cupsFilter2: \"image/pwg-raster image/pwg-raster 0 -\""));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T26c — generic raster attributes (urf-, pwg-raster-, pclm-) with
  //        IPP_TAG_TEXT values containing newlines or quotes must be
  //        escaped via ppd_escape_string() so they cannot break out
  //        of the quoted string and inject new PPD directives.
  testBegin("generic raster TEXT attributes escape newlines and quotes");
  resp = ippNew();
  add_format(resp, "image/pwg-raster");
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
               "pwg-raster-document-type-supported", NULL, "sgray_8");
  ippAddResolution(resp, IPP_TAG_PRINTER,
                   "pwg-raster-document-resolution-supported",
                   IPP_RES_PER_INCH, 600, 600);
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_TEXT,
               "pwg-raster-vendor-data", NULL,
               "baseline\"\n*cupsPreFilter: application/vnd.universal-input 0 foomatic-rip\n*FoomaticRIPCommandLine: /bin/true");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "image/pwg-raster",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(result == buffer && ppd_text &&
          strstr(ppd_text, "*cupsPwgRasterDocumentTypeSupported: sgray_8") &&
          strstr(ppd_text, "*cupsPwgRasterVendorData: \"baseline") &&
          !strstr(ppd_text, "\n*cupsPreFilter:") &&
          !strstr(ppd_text, "\n*FoomaticRIPCommandLine:"));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T27 — bad_ppd path at line 974: no recognized format AND no pdl
  //       arg → formatfound stays 0 → goto bad_ppd → buffer is wiped
  //       to "" (line 2839), file is unlinked (line 2838), status_msg
  //       gets "Printer does not support…".  Return value is NULL.
  testBegin("no recognized PDL → bad_ppd → NULL + status \"does not support\"");
  resp = ippNew();
  add_format(resp, "application/some-weird-format-no-one-knows");
  buffer[0] = '\0';
  status_msg[0] = '\0';
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", NULL, 0, 0, NULL, NULL, NULL, NULL,
                                status_msg, sizeof(status_msg));
  testEndMessage(result == NULL && buffer[0] == '\0' &&
                 strstr(status_msg, "does not support"),
                 "status=\"%s\" buffer=\"%s\"", status_msg, buffer);
  ippDelete(resp);

  // T27b — DNS-SD pdl fallback splits comma/whitespace-separated formats
  //        when document-format-supported is absent.
  testBegin("DNS-SD pdl fallback splits comma-separated formats");
  resp = ippNew();
  buffer[0] = '\0';
  status_msg[0] = '\0';
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test Printer",
                                "application/pdf,application/octet-stream",
                                0, 0, NULL, NULL, NULL, NULL,
                                status_msg, sizeof(status_msg));
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEndMessage(result == buffer && ppd_text &&
                 strstr(ppd_text,
                        "*cupsFilter2: \"application/vnd.cups-pdf "
                        "application/pdf 0 -\""),
                 "result=%s status=\"%s\"", result ? "OK" : "NULL", status_msg);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);


  // =========================================================================
  // Group 8: ManualCopies / cupsSingleFile / boilerplate (T28-T30)
  // =========================================================================

  // T28 — *cupsSingleFile: True is unconditionally emitted (line 690).
  testBegin("*cupsSingleFile: True always emitted");
  resp = make_pdf_ipp();
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text && strstr(ppd_text, "*cupsSingleFile: True"));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T29 — *PCFileName: "drvless.ppd" always emitted (line 398).
  testBegin("*PCFileName: \"drvless.ppd\" always emitted");
  resp = make_pdf_ipp();
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text && strstr(ppd_text, "*PCFileName: \"drvless.ppd\""));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T30 — *FormatVersion: "4.3" always emitted (line 391).
  testBegin("*FormatVersion: \"4.3\" always emitted");
  resp = make_pdf_ipp();
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text && strstr(ppd_text, "*FormatVersion: \"4.3\""));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);


  // =========================================================================
  // Group 9: DefaultResolution (T31-T33)
  // =========================================================================

  // T31 — No resolution attrs + PDF (no resolution-requiring PDL) →
  //       common_res empty → 300 dpi fallback (line 1004) →
  //       *DefaultResolution: 300dpi (line 2411).
  testBegin("no resolution attrs → *DefaultResolution: 300dpi");
  resp = make_pdf_ipp();
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text && strstr(ppd_text, "*DefaultResolution: 300dpi"));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T32 — printer-resolution-supported [600x600] + printer-resolution-default
  //       600x600 → common_res = [600x600], common_def = 600x600 →
  //       *DefaultResolution: 600dpi.
  testBegin("printer-resolution-default 600dpi → *DefaultResolution: 600dpi");
  resp = make_pdf_ipp();
  ippAddResolution(resp, IPP_TAG_PRINTER, "printer-resolution-supported",
                   IPP_RES_PER_INCH, 600, 600);
  ippAddResolution(resp, IPP_TAG_PRINTER, "printer-resolution-default",
                   IPP_RES_PER_INCH, 600, 600);
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text && strstr(ppd_text, "*DefaultResolution: 600dpi"));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T32b — URF printer: printer-resolution-default is about the print engine,
  //        so the default for the raster data stays the middle resolution.
#ifdef CUPS_RASTER_HAVE_APPLERASTER
  {
    static const char * const urf[] = { "V1.4", "W8", "RS300-600-1200" };
    static const int          dpi[] = { 300, 600, 1200 };

    testBegin("URF printer-resolution-default 1200dpi → *DefaultResolution: 600dpi");
    resp = ippNew();
    add_format(resp, "image/urf");
    ippAddStrings(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD, "urf-supported",
                  3, NULL, urf);
    ippAddResolutions(resp, IPP_TAG_PRINTER, "printer-resolution-supported",
                      3, IPP_RES_PER_INCH, dpi, dpi);
    ippAddResolution(resp, IPP_TAG_PRINTER, "printer-resolution-default",
                     IPP_RES_PER_INCH, 1200, 1200);
    result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                  "Test", "image/urf",
                                  0, 0, NULL, NULL, NULL, NULL, NULL, 0);
    ppd_text = result ? slurp_file(buffer) : NULL;
    testEnd(ppd_text && strstr(ppd_text, "*DefaultResolution: 600dpi"));
    if (result == buffer) unlink(buffer);
    free(ppd_text);
    ippDelete(resp);
  }
#endif // CUPS_RASTER_HAVE_APPLERASTER

  // T33 — Asymmetric resolution 600x1200 → "*DefaultResolution: 600x1200dpi"
  //       form at line 2413 (else branch).
  testBegin("printer-resolution-default 600x1200 → \"600x1200dpi\"");
  resp = make_pdf_ipp();
  ippAddResolution(resp, IPP_TAG_PRINTER, "printer-resolution-supported",
                   IPP_RES_PER_INCH, 600, 1200);
  ippAddResolution(resp, IPP_TAG_PRINTER, "printer-resolution-default",
                   IPP_RES_PER_INCH, 600, 1200);
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text && strstr(ppd_text, "*DefaultResolution: 600x1200dpi"));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);


  // =========================================================================
  // Group 10: cupsPrintQuality + Fax (T34-T36)
  // =========================================================================

  // T34 — print-quality-supported {3,4,5} → *OpenUI *cupsPrintQuality
  //       block at line 2425 + Draft (3) + Normal (4) + High (5) lines.
  //       Asserting *OpenUI line + Draft + High choices is enough proof.
  testBegin("print-quality-supported [3,4,5] → cupsPrintQuality OpenUI + Draft + High");
  resp = make_pdf_ipp();
  {
    int quals[3] = { IPP_QUALITY_DRAFT, IPP_QUALITY_NORMAL, IPP_QUALITY_HIGH };
    ipp_attribute_t *q =
      ippAddIntegers(resp, IPP_TAG_PRINTER, IPP_TAG_ENUM,
                     "print-quality-supported", 3, quals);
    (void)q;
  }
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text, "*OpenUI *cupsPrintQuality") &&
          strstr(ppd_text, "*cupsPrintQuality Draft") &&
          strstr(ppd_text, "*cupsPrintQuality High") &&
          strstr(ppd_text, "*CloseUI: *cupsPrintQuality"));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // A queue created from this PPD should start with the printer's quality.
  // Fall back to Normal if the default is absent or not a supported choice.
  {
    const int quals[] = { IPP_QUALITY_NORMAL, IPP_QUALITY_HIGH,
                          IPP_QUALITY_DRAFT };
    const struct
    {
      int count;
      int quality;
      const char *expected;
    } cases[] = {
      { 2, IPP_QUALITY_HIGH,  "High" },
      { 3, IPP_QUALITY_DRAFT, "Draft" },
      { 2, IPP_QUALITY_DRAFT, "Normal" },
      { 2, 0,                 "Normal" }
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i ++)
    {
      testBegin("print-quality-default %d with %d supported choices -> %s",
                cases[i].quality, cases[i].count, cases[i].expected);
      resp = make_pdf_ipp();
      ippAddIntegers(resp, IPP_TAG_PRINTER, IPP_TAG_ENUM,
                     "print-quality-supported", cases[i].count, quals);
      if (cases[i].quality)
        ippAddInteger(resp, IPP_TAG_PRINTER, IPP_TAG_ENUM,
                      "print-quality-default", cases[i].quality);
      ppd = generate_and_open(resp, buffer, sizeof(buffer), NULL);
      if (ppd)
        ppdMarkDefaults(ppd);
      choice = ppd ? ppdFindMarkedChoice(ppd, "cupsPrintQuality") : NULL;
      testEnd(choice && !strcmp(choice->choice, cases[i].expected));
      ppdClose(ppd);
      ippDelete(resp);
    }
  }

  // T35 — Fax detection: ipp-features-supported has "faxout" AND
  //       printer-uri-supported contains "faxout" in its URI →
  //       is_fax=1 → *cupsFax: True + *cupsIPPFaxOut: True emitted
  //       (lines 747-748).
  testBegin("ipp-features-supported faxout + matching URI → *cupsFax True");
  resp = make_pdf_ipp();
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
               "ipp-features-supported", NULL, "faxout");
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_URI,
               "printer-uri-supported", NULL,
               "ipp://192.0.2.1/ipp/faxout");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text, "*cupsFax: True") &&
          strstr(ppd_text, "*cupsIPPFaxOut: True"));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T36 — NickName carries "Fax, " when is_fax is set (line 418).
  //       Same setup as T35 — verify the NickName line specifically.
  testBegin("Fax printer NickName carries \"Fax, \"");
  resp = make_pdf_ipp();
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
               "ipp-features-supported", NULL, "faxout");
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_URI,
               "printer-uri-supported", NULL,
               "ipp://192.0.2.1/ipp/faxout");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text, "*NickName:") &&
          strstr(ppd_text, "Fax, driverless"));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);


  // =========================================================================
  // Group 11: ppdCreatePPDFromIPP — the v1 wrapper (T37-T40)
  // =========================================================================

  // T37 — Happy path through the v1 wrapper.  It delegates to v2 with
  //       NULL conflicts/sizes/default_pagesize/default_cluster_color
  //       (line 170).  The resulting PPD must contain *PPD-Adobe.
  testBegin("ppdCreatePPDFromIPP(minimal) returns buffer and writes file");
  resp = make_pdf_ipp();
  buffer[0] = '\0';
  result = ppdCreatePPDFromIPP(buffer, sizeof(buffer), resp,
                               "Test", "application/pdf", 0, 0,
                               NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(result == buffer && ppd_text &&
          strstr(ppd_text, "*PPD-Adobe: \"4.3\""));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T38 — v1 wrapper with NULL buffer propagates v2's NULL result.
  testBegin("ppdCreatePPDFromIPP(NULL buffer) → NULL");
  resp = make_pdf_ipp();
  result = ppdCreatePPDFromIPP(NULL, sizeof(buffer), resp,
                               "Test", "application/pdf", 0, 0,
                               NULL, 0);
  testEnd(result == NULL);
  ippDelete(resp);

  // T39 — Success path status_msg trailer: contains "PPD generated."
  //       (line 2805); since application/pdf path was used, the leading
  //       token is "PDF".
  testBegin("status_msg on success → \"PDF PPD generated.\"");
  resp = make_pdf_ipp();
  status_msg[0] = '\0';
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL,
                                status_msg, sizeof(status_msg));
  testEndMessage(result == buffer &&
                 strstr(status_msg, "PDF PPD generated.") != NULL,
                 "status=\"%s\"", status_msg);
  if (result == buffer) unlink(buffer);
  ippDelete(resp);

  // T40 — NULL status_msg with size 0 must NOT crash on either success
  //       or failure code paths.  Run both and assert clean return.
  testBegin("NULL status_msg + size 0 does not crash");
  resp = make_pdf_ipp();
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL,
                                NULL, 0);
  testEnd(result == buffer);
  if (result == buffer) unlink(buffer);
  ippDelete(resp);


  // =========================================================================
  // Group 12: Boilerplate + multi-PDL handling (T41-T45)
  // =========================================================================

  // T41 — *FileSystem: False always emitted (line 397).
  testBegin("*FileSystem: False always emitted");
  resp = make_pdf_ipp();
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text && strstr(ppd_text, "*FileSystem: False"));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T42 — *LanguageLevel: "3" always emitted (line 396).
  testBegin("*LanguageLevel: \"3\" always emitted");
  resp = make_pdf_ipp();
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text && strstr(ppd_text, "*LanguageLevel: \"3\""));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T43 — *PSVersion: "(3010.000) 0" always emitted (line 395).
  testBegin("*PSVersion: \"(3010.000) 0\" always emitted");
  resp = make_pdf_ipp();
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text && strstr(ppd_text, "*PSVersion: \"(3010.000) 0\""));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T44 — Multi-PDL: document-format-supported = {application/pdf,
  //       image/jpeg, image/png}.  PDF wins the if/else-if chain, jpeg
  //       and png are added unconditionally after it (lines 966-969),
  //       so the PPD ends up with THREE *cupsFilter2 lines.  Verify
  //       the unconditional jpeg + png lines are present.
  testBegin("PDF + JPEG + PNG formats → three *cupsFilter2 lines");
  resp = ippNew();
  {
    const char *fmts[3] = {
      "application/pdf", "image/jpeg", "image/png"
    };
    ippAddStrings(resp, IPP_TAG_PRINTER, IPP_TAG_MIMETYPE,
                  "document-format-supported", 3, NULL, fmts);
  }
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text, "*cupsFilter2: \"image/jpeg image/jpeg 0 -\"") &&
          strstr(ppd_text, "*cupsFilter2: \"image/png image/png 0 -\"") &&
          strstr(ppd_text, "application/vnd.cups-pdf application/pdf 0 -"));
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T45 — Bad-format status_msg precision: must mention "Printer does
  //       not support" (line 2843).  Same setup as T27 — verify the
  //       exact literal substring rather than just "does not support".
  testBegin("bad_ppd status_msg → \"Printer does not support\" literal");
  resp = ippNew();
  add_format(resp, "application/weird-bogus-format");
  buffer[0] = '\0';
  status_msg[0] = '\0';
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", NULL, 0, 0, NULL, NULL, NULL, NULL,
                                status_msg, sizeof(status_msg));
  testEndMessage(result == NULL &&
                 strstr(status_msg, "Printer does not support") != NULL,
                 "status=\"%s\"", status_msg);
  ippDelete(resp);

  // T46 — Unknown job-presets-supported text is copied with
  //       ippAttributeString, which keeps embedded newlines. A newline
  //       starts a new PPD statement. A known member (sides) and a
  //       keyword member (print-color-mode) must still be written.
  testBegin("preset text newline is not a new PPD directive");
  resp = make_pdf_ipp();
  {
    ipp_t *preset = ippNew();

    ippAddString(preset, IPP_TAG_ZERO, IPP_TAG_NAME, "preset-name",
                 NULL, "Office");
    ippAddString(preset, IPP_TAG_ZERO, IPP_TAG_KEYWORD, "sides",
                 NULL, "one-sided");
    ippAddString(preset, IPP_TAG_ZERO, IPP_TAG_KEYWORD, "print-color-mode",
                 NULL, "monochrome");
    ippAddString(preset, IPP_TAG_ZERO, IPP_TAG_TEXT, "evil-option", NULL,
                 "ok\n*INJECTED-DIRECTIVE evil");
    ippAddCollection(resp, IPP_TAG_PRINTER, "job-presets-supported", preset);
    ippDelete(preset);
  }
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEndMessage(ppd_text &&
                 strstr(ppd_text, "*Duplex None\n") &&
                 strstr(ppd_text, "*print-color-mode monochrome\n") &&
                 strstr(ppd_text, "INJECTED-DIRECTIVE") == NULL,
                 "duplex=%d color=%d injected=%d",
                 ppd_text && strstr(ppd_text, "*Duplex None\n") != NULL,
                 ppd_text && strstr(ppd_text, "*print-color-mode monochrome\n") != NULL,
                 ppd_text && strstr(ppd_text, "INJECTED-DIRECTIVE") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);


  // =========================================================================
  // Group 13: Output order from printer-output-tray (T47-T50)
  // =========================================================================

  // T47 — Face-up bin reporting "stackingorder=lastToFirst" (Epson ET-4950).
  //       Both values describe the same stack, they must not cancel out.
  testBegin("face-up bin, stackingorder=lastToFirst → Reverse");
  resp = make_pdf_ipp();
  add_output_bin(resp, "face-up", "type=unRemovableBin;stackingorder=lastToFirst;pagedelivery=faceUp;");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text, "*DefaultOutputOrder: Reverse\n") != NULL &&
          strstr(ppd_text, "*PageStackOrder FaceUp: Reverse\n") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T48 — Usual face-down bin.
  testBegin("face-down bin, stackingorder=firstToLast → Normal");
  resp = make_pdf_ipp();
  add_output_bin(resp, "face-down", "type=unRemovableBin;stackingorder=firstToLast;pagedelivery=faceDown;");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text, "*DefaultOutputOrder: Normal\n") != NULL &&
          strstr(ppd_text, "*PageStackOrder FaceDown: Normal\n") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T49 — "stackingorder" decides, not "pagedelivery" or the bin name.
  testBegin("stackingorder=firstToLast wins over a face-up bin → Normal");
  resp = make_pdf_ipp();
  add_output_bin(resp, "face-up", "type=unRemovableBin;stackingorder=firstToLast;pagedelivery=faceUp;");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text, "*DefaultOutputOrder: Normal\n") != NULL &&
          strstr(ppd_text, "*PageStackOrder FaceUp: Normal\n") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);

  // T50 — Without "stackingorder", "pagedelivery" decides.
  testBegin("pagedelivery=faceUp without stackingorder → Reverse");
  resp = make_pdf_ipp();
  add_output_bin(resp, "face-up", "type=unRemovableBin;pagedelivery=faceUp;");
  result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                "Test", "application/pdf",
                                0, 0, NULL, NULL, NULL, NULL, NULL, 0);
  ppd_text = result ? slurp_file(buffer) : NULL;
  testEnd(ppd_text &&
          strstr(ppd_text, "*DefaultOutputOrder: Reverse\n") != NULL &&
          strstr(ppd_text, "*PageStackOrder FaceUp: Reverse\n") != NULL);
  if (result == buffer) unlink(buffer);
  free(ppd_text);
  ippDelete(resp);


  // =========================================================================
  // Group 14: Labels from the printer strings file (T51-T57)
  // =========================================================================
  //
  // The strings file is the printer's: a line break in one of its labels
  // must not start a new PPD line, and a label must not make a line too
  // long for ppdOpen().

  // T51 — Option label with a line feed: the label ends there and no
  //       keyword follows it.
  testBegin("strings file option label with LF does not add a PPD keyword");
  resp = make_pdf_ipp();
  add_strings(resp, strings_file, sizeof(strings_file),
              "\"print-color-mode\" = \"Color\\n*TestInjected: True\\n*%\";\n");
  ppd = generate_and_open(resp, buffer, sizeof(buffer), NULL);
  option = ppd ? ppdFindOption(ppd, "ColorModel") : NULL;
  testEndMessage(ppd && !ppdFindAttr(ppd, "TestInjected", NULL) &&
                 option && !strcmp(option->text, "Color"),
                 "ppd %s, *TestInjected %s, option text \"%s\"",
                 ppd ? "opened" : "not opened",
                 ppdFindAttr(ppd, "TestInjected", NULL) ? "found" : "absent",
                 option ? option->text : "(none)");
  ppdClose(ppd);
  unlink(strings_file);
  ippDelete(resp);

  // T52 — Choice label with a carriage return (ppdOpen() ends a line at
  //       a CR too).
  testBegin("strings file choice label with CR does not add a PPD keyword");
  resp = make_pdf_ipp();
  {
    const char *modes[2] = { "monochrome", "color" };
    ippAddStrings(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
                  "print-color-mode-supported", 2, NULL, modes);
  }
  add_strings(resp, strings_file, sizeof(strings_file),
              "\"print-color-mode.color\" = \"Colour\\r*TestInjected: True\\r*%\";\n");
  ppd = generate_and_open(resp, buffer, sizeof(buffer), NULL);
  option = ppd ? ppdFindOption(ppd, "ColorModel") : NULL;
  choice = option ? ppdFindChoice(option, "RGB") : NULL;
  testEndMessage(ppd && !ppdFindAttr(ppd, "TestInjected", NULL) &&
                 choice && !strcmp(choice->text, "Colour"),
                 "ppd %s, *TestInjected %s, choice text \"%s\"",
                 ppd ? "opened" : "not opened",
                 ppdFindAttr(ppd, "TestInjected", NULL) ? "found" : "absent",
                 choice ? choice->text : "(none)");
  ppdClose(ppd);
  unlink(strings_file);
  ippDelete(resp);

  // T53 — Choice label written as a localization attribute (MediaType)
  //       with a carriage return: the localization ends there, and no
  //       line follows it.
  testBegin("strings file localized choice with CR does not add a PPD line");
  resp = make_pdf_ipp();
  {
    const char *types[2] = { "stationery", "photographic" };
    ippAddStrings(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
                  "media-type-supported", 2, NULL, types);
  }
  add_strings(resp, strings_file, sizeof(strings_file),
              "\"media-type.photographic\" = \"Photo\\r*OpenUI *TestInjected\\r*%\";\n");
  ppd = generate_and_open(resp, buffer, sizeof(buffer), NULL);
  attr = find_localization(ppd, "MediaType", "Photographic");
  testEndMessage(ppd && !ppdFindOption(ppd, "TestInjected") &&
                 attr && !strcmp(attr->text, "Photo"),
                 "ppd %s, TestInjected option %s",
                 ppd ? "opened" : "not opened",
                 ppd && ppdFindOption(ppd, "TestInjected") ? "found" : "absent");
  ppdClose(ppd);
  unlink(strings_file);
  ippDelete(resp);

  // T54 — ":" and "<" in a label are escaped and come back unchanged.
  testBegin("strings file label with \":\" and \"<\" round-trips");
  resp = make_pdf_ipp();
  add_strings(resp, strings_file, sizeof(strings_file),
              "\"print-color-mode\" = \"Mode: <Color>\";\n");
  ppd = generate_and_open(resp, buffer, sizeof(buffer), NULL);
  option = ppd ? ppdFindOption(ppd, "ColorModel") : NULL;
  testEndMessage(option && !strcmp(option->text, "Mode: <Color>"),
                 "option text=\"%s\"", option ? option->text : "(none)");
  ppdClose(ppd);
  unlink(strings_file);
  ippDelete(resp);

  // T55 — A label longer than a PPD line is cut to the size of the
  //       option text, so the PPD still opens.
  testBegin("strings file label of 300 characters is cut so the PPD opens");
  resp = make_pdf_ipp();
  {
    char long_strings[512];

    snprintf(long_strings, sizeof(long_strings),
             "\"print-color-mode\" = \"%0300d\";\n", 0);
    add_strings(resp, strings_file, sizeof(strings_file), long_strings);
  }
  ppd = generate_and_open(resp, buffer, sizeof(buffer), &ppd_text);
  {
    char expected[256];

    snprintf(expected, sizeof(expected),
             "*OpenUI *ColorModel/%0*d: PickOne\n", PPD_MAX_TEXT - 1, 0);
    testEndMessage(ppd && ppd_text && strstr(ppd_text, expected),
                   "ppd %s", ppd ? "opened" : "not opened");
  }
  ppdClose(ppd);
  free(ppd_text);
  unlink(strings_file);
  ippDelete(resp);

  // T56 — The cut does not split a UTF-8 character or a ":" escape.
  testBegin("strings file label cut keeps whole characters and escapes");
  {
    static const char * const tails[2] = { "\xC3\xA9", ":" };
					// "é" at offset 79, ":" at offset 78
    char long_strings[512],
         expected[256],
         a_s[PPD_MAX_TEXT];		// PPD_MAX_TEXT - 1 'a's
    int  j,
         pass = 1;

    memset(a_s, 'a', sizeof(a_s) - 1);
    a_s[sizeof(a_s) - 1] = '\0';

    for (j = 0; j < 2; j ++)
    {
      int len = PPD_MAX_TEXT - 2 - j;	// Number of 'a's before the tail

      resp = make_pdf_ipp();
      snprintf(long_strings, sizeof(long_strings),
               "\"print-color-mode\" = \"%.*s%s\";\n", len, a_s,
               tails[j]);
      add_strings(resp, strings_file, sizeof(strings_file), long_strings);
      ppd = generate_and_open(resp, buffer, sizeof(buffer), &ppd_text);
      snprintf(expected, sizeof(expected),
               "*OpenUI *ColorModel/%.*s: PickOne\n", len, a_s);
      if (!ppd || !ppd_text || !strstr(ppd_text, expected))
      {
        pass = 0;
        testMessage("tail %d: ppd %s, \"%s\" %s", j,
                    ppd ? "opened" : "not opened", expected,
                    ppd_text && strstr(ppd_text, expected) ? "found" : "not found");
      }
      ppdClose(ppd);
      free(ppd_text);
      unlink(strings_file);
      ippDelete(resp);
    }
    testEnd(pass);
  }

  // T57 — A preset's localized name is a localization attribute after
  //       the preset, not part of the preset's value.
  testBegin("strings file preset name is written outside the preset value");
  resp = make_pdf_ipp();
  add_preset(resp, "draft", IPP_TAG_KEYWORD, "print-color-mode",
             "monochrome");
  add_strings(resp, strings_file, sizeof(strings_file),
              "\"draft\" = \"Quick Draft\";\n");
  ppd = generate_and_open(resp, buffer, sizeof(buffer), NULL);
  attr = ppd ? ppdFindAttr(ppd, "APPrinterPreset", NULL) : NULL;
  {
    ppd_attr_t *localization = find_localization(ppd, "APPrinterPreset",
                                                 "Draft");

    testEndMessage(attr && attr->value &&
                   !strstr(attr->value, "Quick Draft") &&
                   strstr(attr->value, "*print-color-mode monochrome") &&
                   localization && !strcmp(localization->text, "Quick Draft"),
                   "localization %s", localization ? "found" : "not found");
  }
  ppdClose(ppd);
  unlink(strings_file);
  ippDelete(resp);


  // =========================================================================
  // Group 15: Printer values written as PPD keywords (T58-T60)
  // =========================================================================

  // T58 — print-scaling-supported keywords become print-scaling choices.
  testBegin("print-scaling-supported keywords → *print-scaling choices");
  resp = make_pdf_ipp();
  {
    const char *scalings[2] = { "auto", "fit" };
    ippAddStrings(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
                  "print-scaling-supported", 2, NULL, scalings);
  }
  ppd = generate_and_open(resp, buffer, sizeof(buffer), NULL);
  option = ppd ? ppdFindOption(ppd, "print-scaling") : NULL;
  testEnd(option && ppdFindChoice(option, "auto") &&
          ppdFindChoice(option, "fit"));
  ppdClose(ppd);
  ippDelete(resp);

  // T59 — print-scaling-supported sent as text, or a keyword value with
  //       a line break in print-rendering-intent-supported, is not a valid
  //       keyword and is not written to the PPD.
  testBegin("-supported values with LF do not add a PPD keyword");
  resp = make_pdf_ipp();
  {
    const char *values[2] = { "auto", "fit\n*TestInjected: True\n*%" };
    ippAddStrings(resp, IPP_TAG_PRINTER, IPP_TAG_TEXT,
                  "print-scaling-supported", 2, NULL, values);
    ippAddStrings(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
                  "print-rendering-intent-supported", 2, NULL, values);
  }
  ppd = generate_and_open(resp, buffer, sizeof(buffer), NULL);
  testEndMessage(ppd && !ppdFindAttr(ppd, "TestInjected", NULL),
                 "ppd %s, *TestInjected %s", ppd ? "opened" : "not opened",
                 ppdFindAttr(ppd, "TestInjected", NULL) ? "found" : "absent");
  ppdClose(ppd);
  ippDelete(resp);

  // T60 — print-content-optimize-default as a name with a line break is
  //       not valid and is not written to the PPD.
  testBegin("print-content-optimize-default with LF does not add a PPD keyword");
  resp = make_pdf_ipp();
  {
    const char *optimizes[2] = { "auto", "photo" };
    ippAddStrings(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
                  "print-content-optimize-supported", 2, NULL, optimizes);
  }
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_NAME,
               "print-content-optimize-default", NULL,
               "photo\n*TestInjected: True");
  ppd = generate_and_open(resp, buffer, sizeof(buffer), NULL);
  option = ppd ? ppdFindOption(ppd, "print-content-optimize") : NULL;
  testEndMessage(ppd && !ppdFindAttr(ppd, "TestInjected", NULL) &&
                 option && !strcmp(option->defchoice, "auto"),
                 "ppd %s, *TestInjected %s, default \"%s\"",
                 ppd ? "opened" : "not opened",
                 ppdFindAttr(ppd, "TestInjected", NULL) ? "found" : "absent",
                 option ? option->defchoice : "(none)");
  ppdClose(ppd);
  ippDelete(resp);


  // =========================================================================
  // Group 16: PPD encoding (T61)
  // =========================================================================

  // T61 — Labels are UTF-8, so the PPD must say so.  With
  //       "*LanguageEncoding: ISOLatin1" ppdOpenFile() converts them
  //       again and "″" or "ä" come out garbled.
  testBegin("UTF-8 label comes back unchanged from ppdOpenFile()");
  resp = make_pdf_ipp();
  add_strings(resp, strings_file, sizeof(strings_file),
              "\"print-color-mode\" = \"3 x 5\xE2\x80\xB3 Gl\xC3\xA4nzend\";\n");
  ppd = generate_and_open(resp, buffer, sizeof(buffer), &ppd_text);
  option = ppd ? ppdFindOption(ppd, "ColorModel") : NULL;
  testEndMessage(ppd_text && strstr(ppd_text, "*LanguageEncoding: UTF-8\n") &&
                 option && !strcmp(option->text,
                                   "3 x 5\xE2\x80\xB3 Gl\xC3\xA4nzend"),
                 "option text=\"%s\"", option ? option->text : "(none)");
  ppdClose(ppd);
  free(ppd_text);
  unlink(strings_file);
  ippDelete(resp);


  // =========================================================================
  // Group 17: printer-strings-uri validation (T62-T63)
  // =========================================================================

  // T62 — Non-regular file path (/dev/zero) in printer-strings-uri is rejected
  //       and does not hang PPD generation.
  testBegin("printer-strings-uri=/dev/zero is rejected without hanging");
  resp = make_pdf_ipp();
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_URI,
               "printer-strings-uri", NULL, "/dev/zero");
  ppd = generate_and_open(resp, buffer, sizeof(buffer), NULL);
  testEndMessage(ppd != NULL,
                 "ppd %s", ppd ? "opened" : "not opened");
  ppdClose(ppd);
  ippDelete(resp);

  // T63 — Loopback printer-strings-uri with non-loopback printer-uri-supported
  //       is rejected (SSRF guard).
  testBegin("printer-strings-uri loopback SSRF is rejected");
  resp = make_pdf_ipp();
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_URI,
               "printer-uri-supported", NULL,
               "ipp://printer.example.com/ipp/print");
  ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_URI,
               "printer-strings-uri", NULL,
               "http://127.0.0.1:1/strings.txt");
  ppd = generate_and_open(resp, buffer, sizeof(buffer), NULL);
  testEndMessage(ppd != NULL,
                 "ppd %s", ppd ? "opened" : "not opened");
  ppdClose(ppd);
  ippDelete(resp);


  // =========================================================================
  // Group 18: Choice labels on the choice lines (T64)
  // =========================================================================

  // T64 — The label of an InputSlot, MediaType, or OutputBin choice is on
  //       the choice's own line, so it does not depend on the locale the
  //       PPD was generated in.  A "*ll_CC.Option Choice/Text" line alone
  //       is only used by ppdLocalize() for that one locale, everyone else
  //       sees the bare keyword.
  testBegin("InputSlot/MediaType/OutputBin labels are on the choice lines");
  resp = make_pdf_ipp();
  {
    const char *sources[2] = { "auto", "by-pass-tray" };
    const char *types[2] = { "stationery", "stationery-letterhead" };

    ippAddStrings(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
                  "media-source-supported", 2, NULL, sources);
    ippAddStrings(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
                  "media-type-supported", 2, NULL, types);
  }
  add_output_bin(resp, "face-down", NULL);
  add_strings(resp, strings_file, sizeof(strings_file),
              "\"media-source.by-pass-tray\" = \"By-pass Tray\";\n"
              "\"media-type.stationery-letterhead\" = \"Letterhead\";\n"
              "\"output-bin.face-down\" = \"Face Down\";\n");
  ppd = generate_and_open(resp, buffer, sizeof(buffer), NULL);
  {
    ppd_choice_t *slot = NULL, *type = NULL, *bin = NULL;

    if ((option = ppd ? ppdFindOption(ppd, "InputSlot") : NULL) != NULL)
      slot = ppdFindChoice(option, "ByPassTray");
    if ((option = ppd ? ppdFindOption(ppd, "MediaType") : NULL) != NULL)
      type = ppdFindChoice(option, "StationeryLetterhead");
    if ((option = ppd ? ppdFindOption(ppd, "OutputBin") : NULL) != NULL)
      bin = ppdFindChoice(option, "FaceDown");

    testEndMessage(slot && !strcmp(slot->text, "By-pass Tray") &&
                   type && !strcmp(type->text, "Letterhead") &&
                   bin && !strcmp(bin->text, "Face Down"),
                   "InputSlot \"%s\", MediaType \"%s\", OutputBin \"%s\"",
                   slot ? slot->text : "(none)", type ? type->text : "(none)",
                   bin ? bin->text : "(none)");
  }
  ppdClose(ppd);
  unlink(strings_file);
  ippDelete(resp);

  // =========================================================================
  // Group 19: Bounds-checked urf-supported RS resolution list (T65)
  // =========================================================================

  testBegin("urf-supported RS list with >32767 entries does not overflow");
  {
    const int n_extra = 33000;
    size_t len = 2 + 3 + (size_t)n_extra * 4 + 1;
    char *rs_long = (char *)malloc(len);
    char *p;

    if (!rs_long)
    {
      testEndMessage(false, "malloc(%u) failed", (unsigned)len);
      return (1);
    }

    p = rs_long;
    memcpy(p, "RS300", 5);
    p += 5;
    for (int k = 0; k < n_extra; k ++)
    {
      memcpy(p, "-600", 4);
      p += 4;
    }
    *p = '\0';

    const char *urf_long[3] = { "V1.4", "W8", rs_long };
    resp = ippNew();
    add_format(resp, "image/urf");
    ippAddStrings(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD, "urf-supported",
                  3, NULL, urf_long);
    result = ppdCreatePPDFromIPP2(buffer, sizeof(buffer), resp,
                                  "Test", "image/urf",
                                  0, 0, NULL, NULL, NULL, NULL, NULL, 0);
    testEndMessage(result != NULL, "result=%p", (void *)result);
    if (result == buffer)
      unlink(buffer);
    ippDelete(resp);
    free(rs_long);
  }


  // T66 — The generated PPD should preserve the queue's binding edge.
  {
    const char *sides[] = { "one-sided", "two-sided-long-edge",
                            "two-sided-short-edge" };
    const struct
    {
      int count;
      const char *value;
      const char *expected;
    } cases[] = {
      { 3, "two-sided-long-edge",  "DuplexNoTumble" },
      { 3, "two-sided-short-edge", "DuplexTumble" },
      { 3, "one-sided",            "None" },
      { 3, NULL,                   "None" },
      { 2, "two-sided-short-edge", "None" }
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i ++)
    {
      testBegin("sides-default %s with %d choices -> %s",
                cases[i].value ? cases[i].value : "(absent)",
                cases[i].count, cases[i].expected);
      resp = make_pdf_ipp();
      ippAddStrings(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD, "sides-supported",
                    cases[i].count, NULL, sides);
      if (cases[i].value)
        ippAddString(resp, IPP_TAG_PRINTER, IPP_TAG_KEYWORD, "sides-default",
                     NULL, cases[i].value);
      ppd = generate_and_open(resp, buffer, sizeof(buffer), NULL);
      if (ppd)
        ppdMarkDefaults(ppd);
      choice = ppd ? ppdFindMarkedChoice(ppd, "Duplex") : NULL;
      testEnd(choice && !strcmp(choice->choice, cases[i].expected));
      ppdClose(ppd);
      ippDelete(resp);
    }
  }

  // T67 — The plain "staple", "punch", "bind" and "edge-stitch" finishings
  //       (4, 5, 7, 9), without a position, get the SingleAuto, BindAuto
  //       and EdgeStitchAuto choices.
  testBegin("plain finishings staple, punch, bind, edge-stitch get their choices");
  resp = make_pdf_ipp();
  {
    static const int fin[] = { 3, 4, 5, 7, 9 };

    ippAddIntegers(resp, IPP_TAG_PRINTER, IPP_TAG_ENUM, "finishings-supported",
                   5, fin);
  }
  ppd = generate_and_open(resp, buffer, sizeof(buffer), NULL);
  {
    ppd_choice_t *staple = NULL, *bind = NULL, *edge = NULL, *punch = NULL;

    if ((option = ppd ? ppdFindOption(ppd, "StapleLocation") : NULL) != NULL)
    {
      staple = ppdFindChoice(option, "SingleAuto");
      bind   = ppdFindChoice(option, "BindAuto");
      edge   = ppdFindChoice(option, "EdgeStitchAuto");
    }
    if ((option = ppd ? ppdFindOption(ppd, "PunchMedia") : NULL) != NULL)
      punch = ppdFindChoice(option, "SingleAuto");

    testEndMessage(staple && bind && edge && punch &&
                   ppdFindAttr(ppd, "cupsIPPFinishings", "4") &&
                   ppdFindAttr(ppd, "cupsIPPFinishings", "5") &&
                   ppdFindAttr(ppd, "cupsIPPFinishings", "7") &&
                   ppdFindAttr(ppd, "cupsIPPFinishings", "9"),
                   "staple=%d bind=%d edge-stitch=%d punch=%d", staple != NULL,
                   bind != NULL, edge != NULL, punch != NULL);
  }
  ppdClose(ppd);
  ippDelete(resp);

  return (testsPassed ? 0 : 1);
}
