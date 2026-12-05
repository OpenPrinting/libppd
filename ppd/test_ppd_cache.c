//
// PPD cache API unit tests for libppd.
//
// Copyright © 2026 by OpenPrinting.
//
// Licensed under Apache License v2.0.  See the file "LICENSE" for more
// information.
//
// Tests covered (65 assertions across 13 groups):
//
//   Group 1  (T01-T07)  NULL-pc guard checks — every public function that
//                       accepts a ppd_cache_t* must return NULL/no-crash when
//                       pc is NULL.
//   Group 2  (T08-T12)  ppdPwgPpdizeName() — IPP dashed keyword →
//                       PPD CamelCase conversion, including guard conditions.
//   Group 3  (T13-T16)  ppdPwgUnppdizeName() — PPD CamelCase → IPP
//                       lowercase-dashed conversion, including the already-
//                       lowercase fast path and digit-boundary dash insertion.
//   Group 4  (T17-T22)  ppdCacheCreateWithPPD() happy path — cache is created
//                       and all four collection arrays are non-empty.
//   Group 5  (T23-T28)  NULL-keyword guards with a valid pc — the second NULL-
//                       arg branch of each lookup function.
//   Group 6  (T29-T33)  OutputBin bi-directional lookup:
//                         GetBin by PPD name, GetBin by PWG name, miss;
//                         GetOutputBin by PWG name, miss.
//   Group 7  (T34-T37)  InputSlot bi-directional lookup:
//                         GetSource PPD→PWG, PWG→PWG; miss; GetInputSlot
//                         PWG→PPD.
//   Group 8  (T38-T42)  MediaType bi-directional lookup:
//                         GetType PPD→PWG, PWG→PWG; miss; GetMediaType
//                         PWG→PPD; NULL-keyword guard.
//   Group 9  (T43-T46)  ppdCacheGetPageSize() — PPD name, exact flag, PWG
//                       name, and unknown-keyword miss.
//   Group 10 (T47-T52)  ppdCacheGetSize()/ppdCacheGetSize2() — PPD name,
//                       PWG name, custom-size in points, custom-size in
//                       inches, bare-"Custom" (no ppd_size → NULL), miss.
//   Group 11 (T53-T56)  ppdConvertOptions() — ColorModel FastGray/Gray to
//                       print-color-mode, with and without bi-level support.
//   Group 12 (T57-T62)  ppdCacheAssignPresets() via ppdCacheCreateWithPPD() —
//                       Resolution choices whose pixel count does not fit in
//                       32 bits (65536x65536) are ranked against the default
//                       resolution, as the default and as a choice.
//   Group 13 (T63-T65)  ppdCacheGetPageSize() — of two sizes within 5 points
//                       of the request (Legal, B-Oficio) the closest wins.
//
// Design: entirely hermetic — the PPD is loaded from a static string via
// tmpfile() + ppdOpen() so no external files are required at build or CI
// time.  Only the keywords needed to exercise the targeted code paths are
// included in the PPD text.
//

#include <ppd/ppd.h>
#include "test-internal.h"
#include <stdio.h>
#include <string.h>


//
// Minimal self-contained PPD content.
//
// PageSize Letter + A4:
//   Populate pc->sizes[]; Letter gives us a known PPD name ("Letter") and
//   a known PWG name ("na_letter_8.5x11in") for exact-match lookups.
//
// VariablePaperSize / ParamCustomPageSize / HWMargins:
//   Enable ppd->variable_sizes so ppdCacheCreateWithPPD() fills
//   pc->custom_min/max_* — required for the Custom.WxH parsing paths in
//   ppdCacheGetSize2().  Range chosen: 36–1000 pt ≈ 1270–35277 in 2540ths,
//   so Custom.72x72 (72 pt = 1 inch = 2540 units) falls comfortably inside.
//
// InputSlot Cassette / Upper:
//   "Cassette" hits the hardcoded branch → PWG "main".
//   "Upper"    hits the hardcoded branch → PWG "top".
//
// MediaType Plain / Gloss:
//   "Plain" prefix-matches standard_types[5] → PWG "stationery".
//   "Gloss" prefix-matches standard_types[5] → PWG "photographic-glossy".
//
// OutputBin StandardBin / FaceUp:
//   Both fall through to ppdPwgUnppdizeName():
//     "StandardBin" → "standard-bin"   (CamelCase, two words)
//     "FaceUp"      → "face-up"        (CamelCase, two words)
//
// ColorModel Gray / FastGray (default FastGray):
//   FastGray is the choice ppdCreatePPDFromIPP2() emits for "bi-level";
//   used by the ppdConvertOptions() checks in Group 11.
//

static const char test_ppd_text[] =
  "*PPD-Adobe: \"4.3\"\n"
  "*FormatVersion: \"4.3\"\n"
  "*FileVersion: \"1.0\"\n"
  "*LanguageVersion: English\n"
  "*LanguageEncoding: ISOLatin1\n"
  "*PCFileName: \"CACHETEST.PPD\"\n"
  "*Product: \"(CacheTest)\"\n"
  "*ModelName: \"PPD Cache Test Printer\"\n"
  "*ShortNickName: \"CacheTest\"\n"
  "*NickName: \"PPD Cache Test Printer\"\n"
  "*PSVersion: \"(3010.000) 0\"\n"
  "*LanguageLevel: \"3\"\n"
  "*ColorDevice: False\n"
  "*DefaultColorSpace: Gray\n"
  "*FileSystem: False\n"
  "*Throughput: \"1\"\n"
  "*LandscapeOrientation: Plus90\n"
  "*TTRasterizer: Type42\n"
  "*DefaultResolution: 600dpi\n"
  // Page sizes
  "*OpenUI *PageSize/Media Size: PickOne\n"
  "*OrderDependency: 10 AnySetup *PageSize\n"
  "*DefaultPageSize: Letter\n"
  "*PageSize Letter/US Letter: \"<</PageSize[612 792]>>setpagedevice\"\n"
  "*PageSize A4/A4: \"<</PageSize[595 842]>>setpagedevice\"\n"
  "*CloseUI: *PageSize\n"
  "*OpenUI *PageRegion: PickOne\n"
  "*OrderDependency: 10 AnySetup *PageRegion\n"
  "*DefaultPageRegion: Letter\n"
  "*PageRegion Letter: \"<</PageSize[612 792]>>setpagedevice\"\n"
  "*PageRegion A4: \"<</PageSize[595 842]>>setpagedevice\"\n"
  "*CloseUI: *PageRegion\n"
  "*DefaultImageableArea: Letter\n"
  "*ImageableArea Letter: \"18 18 594 774\"\n"
  "*ImageableArea A4: \"18 18 577 824\"\n"
  "*DefaultPaperDimension: Letter\n"
  "*PaperDimension Letter: \"612 792\"\n"
  "*PaperDimension A4: \"595 842\"\n"
  // Custom size: 36–1000 pt range enables ppdCacheGetSize2("Custom.WxH") paths
  "*VariablePaperSize: True\n"
  "*ParamCustomPageSize Width: 1 points 36 1000\n"
  "*ParamCustomPageSize Height: 2 points 36 1000\n"
  "*ParamCustomPageSize WidthOffset: 3 points 0 0\n"
  "*ParamCustomPageSize HeightOffset: 4 points 0 0\n"
  "*ParamCustomPageSize Orientation: 5 int 0 3\n"
  "*HWMargins: 18 18 18 18\n"
  "*CustomPageSize True: \"pop\"\n"
  // Input slots — exercises the hardcoded PPD-choice→PWG keyword table
  "*OpenUI *InputSlot/Paper Source: PickOne\n"
  "*OrderDependency: 20 AnySetup *InputSlot\n"
  "*DefaultInputSlot: Cassette\n"
  "*InputSlot Cassette/Main Tray: \"\"\n"
  "*InputSlot Upper/Upper Tray: \"\"\n"
  "*CloseUI: *InputSlot\n"
  // Media types — exercises standard_types[] prefix-match table
  "*OpenUI *MediaType/Media Type: PickOne\n"
  "*OrderDependency: 30 AnySetup *MediaType\n"
  "*DefaultMediaType: Plain\n"
  "*MediaType Plain/Plain Paper: \"\"\n"
  "*MediaType Gloss/Glossy Photo: \"\"\n"
  "*CloseUI: *MediaType\n"
  // Output bins — exercises ppdPwgUnppdizeName() on choice names
  "*OpenUI *OutputBin/Output Bin: PickOne\n"
  "*OrderDependency: 40 AnySetup *OutputBin\n"
  "*DefaultOutputBin: StandardBin\n"
  "*OutputBin StandardBin/Standard Bin: \"\"\n"
  "*OutputBin FaceUp/Face Up: \"\"\n"
  "*CloseUI: *OutputBin\n"
  // Color models — exercises the ColorModel mapping in ppdConvertOptions()
  "*OpenUI *ColorModel/Color Mode: PickOne\n"
  "*OrderDependency: 50 AnySetup *ColorModel\n"
  "*DefaultColorModel: FastGray\n"
  "*ColorModel Gray/Grayscale: \"\"\n"
  "*ColorModel FastGray/Text: \"\"\n"
  "*CloseUI: *ColorModel\n";


//
// 'color_mode_for()' - Run ppdConvertOptions() and return the
//                      print-color-mode value it sends.
//

static const char *			// O - print-color-mode or "(none)"
color_mode_for(
    ppd_file_t      *ppd,		// I - PPD file
    ppd_cache_t     *pc,		// I - PPD cache
    ipp_attribute_t *supported,		// I - print-color-mode-supported
    const char      *color_model)	// I - ColorModel option or NULL
{
  static char	value[64];		// Returned value
  ipp_t		*request;		// Print-Job request
  ipp_attribute_t *attr;		// print-color-mode attribute
  int		num_options = 0;	// Number of options
  cups_option_t	*options = NULL;	// Options


  if (color_model)
    num_options = cupsAddOption("ColorModel", color_model, num_options,
				&options);

  request = ippNewRequest(IPP_OP_PRINT_JOB);
  ppdConvertOptions(request, ppd, pc, NULL, NULL, supported, "user",
		    "image/pwg-raster", 1, num_options, options);

  if ((attr = ippFindAttribute(request, "print-color-mode",
			       IPP_TAG_KEYWORD)) != NULL)
    snprintf(value, sizeof(value), "%s", ippGetString(attr, 0, NULL));
  else
    snprintf(value, sizeof(value), "(none)");

  ippDelete(request);
  cupsFreeOptions(num_options, options);

  return (value);
}


//
// Minimal PPD for the print-quality presets tests (Group 12); a Resolution
// option is appended to it by test_resolution_presets().  No other option
// sets print quality, so the presets come from the Resolution choices alone.
//

static const char presets_ppd_text[] =
  "*PPD-Adobe: \"4.3\"\n"
  "*FormatVersion: \"4.3\"\n"
  "*FileVersion: \"1.0\"\n"
  "*LanguageVersion: English\n"
  "*LanguageEncoding: ISOLatin1\n"
  "*PCFileName: \"PRESETS.PPD\"\n"
  "*Product: \"(PresetsTest)\"\n"
  "*ModelName: \"PPD Presets Test Printer\"\n"
  "*ShortNickName: \"PresetsTest\"\n"
  "*NickName: \"PPD Presets Test Printer\"\n"
  "*PSVersion: \"(3010.000) 0\"\n"
  "*LanguageLevel: \"3\"\n"
  "*ColorDevice: False\n"
  "*DefaultColorSpace: Gray\n"
  "*FileSystem: False\n"
  "*Throughput: \"1\"\n"
  "*LandscapeOrientation: Plus90\n"
  "*TTRasterizer: Type42\n"
  "*OpenUI *PageSize/Media Size: PickOne\n"
  "*OrderDependency: 10 AnySetup *PageSize\n"
  "*DefaultPageSize: Letter\n"
  "*PageSize Letter/US Letter: \"<</PageSize[612 792]>>setpagedevice\"\n"
  "*CloseUI: *PageSize\n"
  "*OpenUI *PageRegion: PickOne\n"
  "*OrderDependency: 10 AnySetup *PageRegion\n"
  "*DefaultPageRegion: Letter\n"
  "*PageRegion Letter: \"<</PageSize[612 792]>>setpagedevice\"\n"
  "*CloseUI: *PageRegion\n"
  "*DefaultImageableArea: Letter\n"
  "*ImageableArea Letter: \"18 18 594 774\"\n"
  "*DefaultPaperDimension: Letter\n"
  "*PaperDimension Letter: \"612 792\"\n";


//
// Minimal PPD for the closest page size tests (Group 13).  Legal and
// B-Oficio differ by less than 5 points in both dimensions and Legal comes
// first.
//

static const char oficio_ppd_text[] =
  "*PPD-Adobe: \"4.3\"\n"
  "*FormatVersion: \"4.3\"\n"
  "*FileVersion: \"1.0\"\n"
  "*LanguageVersion: English\n"
  "*LanguageEncoding: ISOLatin1\n"
  "*PCFileName: \"OFICIO.PPD\"\n"
  "*Product: \"(OficioTest)\"\n"
  "*ModelName: \"PPD Oficio Test Printer\"\n"
  "*ShortNickName: \"OficioTest\"\n"
  "*NickName: \"PPD Oficio Test Printer\"\n"
  "*PSVersion: \"(3010.000) 0\"\n"
  "*LanguageLevel: \"3\"\n"
  "*ColorDevice: False\n"
  "*DefaultColorSpace: Gray\n"
  "*FileSystem: False\n"
  "*Throughput: \"1\"\n"
  "*LandscapeOrientation: Plus90\n"
  "*TTRasterizer: Type42\n"
  "*OpenUI *PageSize/Media Size: PickOne\n"
  "*OrderDependency: 10 AnySetup *PageSize\n"
  "*DefaultPageSize: Legal\n"
  "*PageSize Legal/US Legal: \"<</PageSize[612 1008]>>setpagedevice\"\n"
  "*PageSize B-Oficio/Oficio: \"<</PageSize[612.2 1006.3]>>setpagedevice\"\n"
  "*CloseUI: *PageSize\n"
  "*OpenUI *PageRegion: PickOne\n"
  "*OrderDependency: 10 AnySetup *PageRegion\n"
  "*DefaultPageRegion: Legal\n"
  "*PageRegion Legal: \"<</PageSize[612 1008]>>setpagedevice\"\n"
  "*PageRegion B-Oficio: \"<</PageSize[612.2 1006.3]>>setpagedevice\"\n"
  "*CloseUI: *PageRegion\n"
  "*DefaultImageableArea: Legal\n"
  "*ImageableArea Legal: \"18 18 594 990\"\n"
  "*ImageableArea B-Oficio: \"18 18 594.2 988.3\"\n"
  "*DefaultPaperDimension: Legal\n"
  "*PaperDimension Legal: \"612 1008\"\n"
  "*PaperDimension B-Oficio: \"612.2 1006.3\"\n";


//
// 'test_resolution_presets()' - Build the cache for presets_ppd_text plus
//                               the given Resolution option and check
//                               which choice the Mono/Draft and Mono/High
//                               presets select.
//

static void
test_resolution_presets(
    const char *title,			// I - Short description of the case
    const char *resolution_ui,		// I - Resolution option PPD text
    const char *draft,			// I - Expected Mono/Draft choice
    const char *high)			// I - Expected Mono/High choice
{
  ppd_file_t	*ppd;			// PPD file handle
  ppd_cache_t	*pc;			// PPD cache
  FILE		*f;			// Temporary FILE for the PPD
  const char	*val;			// Resolution of a preset


  testBegin("ppdCacheCreateWithPPD(%s)", title);
  f = tmpfile();
  if (!f)
  {
    testEndMessage(false, "tmpfile() failed");
    return;
  }
  fputs(presets_ppd_text, f);
  fputs(resolution_ui, f);
  rewind(f);
  ppd = ppdOpen(f);
  fclose(f);
  if (!ppd)
  {
    testEndMessage(false, "ppdOpen failed");
    return;
  }
  if ((pc = ppdCacheCreateWithPPD(ppd)) == NULL)
  {
    testEndMessage(false, "no cache");
    ppdClose(ppd);
    return;
  }
  testEnd(true);

  testBegin("ppdCacheCreateWithPPD(%s) Mono/Draft Resolution=%s", title,
            draft);
  val = cupsGetOption("Resolution",
		      pc->num_presets[PPD_PWG_PRINT_COLOR_MODE_MONOCHROME]
				     [PPD_PWG_PRINT_QUALITY_DRAFT],
		      pc->presets[PPD_PWG_PRINT_COLOR_MODE_MONOCHROME]
				 [PPD_PWG_PRINT_QUALITY_DRAFT]);
  testEndMessage(val != NULL && !strcmp(val, draft), "got \"%s\"",
                 val ? val : "(null)");

  testBegin("ppdCacheCreateWithPPD(%s) Mono/High Resolution=%s", title,
            high);
  val = cupsGetOption("Resolution",
		      pc->num_presets[PPD_PWG_PRINT_COLOR_MODE_MONOCHROME]
				     [PPD_PWG_PRINT_QUALITY_HIGH],
		      pc->presets[PPD_PWG_PRINT_COLOR_MODE_MONOCHROME]
				 [PPD_PWG_PRINT_QUALITY_HIGH]);
  testEndMessage(val != NULL && !strcmp(val, high), "got \"%s\"",
                 val ? val : "(null)");

  ppdCacheDestroy(pc);
  ppdClose(ppd);
}


//
// 'main()' - Run all PPD cache unit tests.
//

int
main(void)
{
  ppd_file_t   *ppd;		// PPD file handle
  ppd_cache_t  *pc;		// PPD cache
  FILE         *f;		// Temporary FILE for the in-memory PPD
  ppd_status_t  err;		// PPD parse error code
  int           line;		// Error line number
  char          name[64];	// Output buffer for name-conversion tests
  const char   *val;		// Return value from lookup functions
  pwg_size_t   *sz;		// Return value from size-record lookups
  int           exact;		// Exact-match flag for ppdCacheGetPageSize
  ipp_t        *attrs;		// Printer attributes for Group 11
  ipp_attribute_t *sup_bilevel,	// print-color-mode-supported with bi-level
		*sup_mono;	// print-color-mode-supported without it
  static const char * const bilevel_modes[] =
  {				// Modes of a printer with 1-bit support
    "bi-level", "monochrome", "color"
  };
  static const char * const mono_modes[] =
  {				// Modes of a printer without 1-bit support
    "monochrome"
  };


  // =========================================================================
  // Group 1: NULL-pc guard checks (T01–T07)
  //
  // Every public function that takes ppd_cache_t* must safely return
  // NULL (or not crash) when that pointer is NULL.  These run before any
  // PPD is opened so there is no dependency on the test PPD content.
  // =========================================================================

  // T01 — ppdCacheDestroy must be a no-op on NULL, never dereference it.
  testBegin("ppdCacheDestroy(NULL pc) does not crash");
  ppdCacheDestroy(NULL);
  testEnd(true);

  // T02 — ppdCacheGetBin: guard `if (!pc || !output_bin)`
  testBegin("ppdCacheGetBin(NULL pc) returns NULL");
  testEnd(ppdCacheGetBin(NULL, "StandardBin") == NULL);

  // T03 — ppdCacheGetOutputBin: guard `if (!pc || !output_bin)`
  testBegin("ppdCacheGetOutputBin(NULL pc) returns NULL");
  testEnd(ppdCacheGetOutputBin(NULL, "standard-bin") == NULL);

  // T04 — ppdCacheGetSource: guard `if (!pc || !input_slot)`
  testBegin("ppdCacheGetSource(NULL pc) returns NULL");
  testEnd(ppdCacheGetSource(NULL, "Cassette") == NULL);

  // T05 — ppdCacheGetType: guard `if (!pc || !media_type)`
  testBegin("ppdCacheGetType(NULL pc) returns NULL");
  testEnd(ppdCacheGetType(NULL, "Plain") == NULL);

  // T06 — ppdCacheGetPageSize: guard `if (!pc || (!job && !keyword))`
  testBegin("ppdCacheGetPageSize(NULL pc) returns NULL");
  testEnd(ppdCacheGetPageSize(NULL, NULL, "Letter", NULL) == NULL);

  // T07 — ppdCacheGetSize: delegates to ppdCacheGetSize2; guard `if (!pc || !page_size)`
  testBegin("ppdCacheGetSize(NULL pc) returns NULL");
  testEnd(ppdCacheGetSize(NULL, "Letter") == NULL);


  // =========================================================================
  // Group 2: ppdPwgPpdizeName() (T08–T12)
  //
  // Converts a lowercase-dashed IPP keyword to CamelCase PPD keyword.
  // Guard: `if (!ipp || !_ppd_isalnum(*ipp)) { *name = '\0'; return; }`
  //   • NULL ipp  → short-circuit on `!ipp`
  //   • ""        → `_ppd_isalnum('\0') == 0`
  //   • "_..."    → `_ppd_isalnum('_') == 0`
  // Happy paths: first char capitalised, each char after '-' capitalised.
  // =========================================================================

  // T08 — NULL pointer: first half of `||` guard fires.
  testBegin("ppdPwgPpdizeName(NULL) produces empty string");
  ppdPwgPpdizeName(NULL, name, sizeof(name));
  testEnd(name[0] == '\0');

  // T09 — Empty string: `_ppd_isalnum('\0')` is 0, guard fires.
  testBegin("ppdPwgPpdizeName(\"\") produces empty string");
  ppdPwgPpdizeName("", name, sizeof(name));
  testEnd(name[0] == '\0');

  // T10 — Non-alnum first char: `_ppd_isalnum('_')` is 0, guard fires.
  testBegin("ppdPwgPpdizeName(\"_invalid\") produces empty string");
  ppdPwgPpdizeName("_invalid", name, sizeof(name));
  testEnd(name[0] == '\0');

  // T11 — Two-word IPP keyword: 'o' → 'O', then '-b' → 'B'.
  testBegin("ppdPwgPpdizeName(\"output-bin\") == \"OutputBin\"");
  ppdPwgPpdizeName("output-bin", name, sizeof(name));
  testEndMessage(!strcmp(name, "OutputBin"), "got \"%s\"", name);

  // T12 — Two-word IPP keyword: 'm' → 'M', then '-t' → 'T'.
  testBegin("ppdPwgPpdizeName(\"media-type\") == \"MediaType\"");
  ppdPwgPpdizeName("media-type", name, sizeof(name));
  testEndMessage(!strcmp(name, "MediaType"), "got \"%s\"", name);


  // =========================================================================
  // Group 3: ppdPwgUnppdizeName() (T13–T16)
  //
  // Converts a PPD CamelCase keyword to lowercase-dashed IPP keyword.
  // Fast path: if the input is already all-lowercase with no uppercase
  //   letters and no dashchars, strlcpy is used directly.
  // Dash-insertion rules:
  //   (a) lower-then-upper transition: "OutputBin" → 't'+'B' → "output-bin"
  //   (b) non-digit-then-digit transition: "Tray1" → 'y'+'1' → "tray-1"
  // =========================================================================

  // T13 — Already-lowercase single word: fast path triggered, returned as-is.
  testBegin("ppdPwgUnppdizeName(\"auto\") == \"auto\" (fast path)");
  ppdPwgUnppdizeName("auto", name, sizeof(name), NULL);
  testEndMessage(!strcmp(name, "auto"), "got \"%s\"", name);

  // T14 — CamelCase, lower-then-upper transition inserts dash.
  testBegin("ppdPwgUnppdizeName(\"OutputBin\") == \"output-bin\"");
  ppdPwgUnppdizeName("OutputBin", name, sizeof(name), NULL);
  testEndMessage(!strcmp(name, "output-bin"), "got \"%s\"", name);

  // T15 — CamelCase, two transitions: 'a'+'T' and 'e'+'p' (no extra dash).
  testBegin("ppdPwgUnppdizeName(\"MediaType\") == \"media-type\"");
  ppdPwgUnppdizeName("MediaType", name, sizeof(name), NULL);
  testEndMessage(!strcmp(name, "media-type"), "got \"%s\"", name);

  // T16 — Digit boundary: non-digit 'y' followed by digit '1' → dash.
  testBegin("ppdPwgUnppdizeName(\"Tray1\") == \"tray-1\"");
  ppdPwgUnppdizeName("Tray1", name, sizeof(name), NULL);
  testEndMessage(!strcmp(name, "tray-1"), "got \"%s\"", name);


  // =========================================================================
  // Group 4: ppdCacheCreateWithPPD() — setup + population checks (T17–T22)
  //
  // Open the in-memory PPD and build the cache.  Abort early if either
  // step fails because every subsequent group depends on a valid pc.
  // =========================================================================

  testBegin("ppdOpen(embedded cache test PPD)");
  f = tmpfile();
  if (!f)
  {
    testEndMessage(false, "tmpfile() failed");
    return (1);
  }
  fputs(test_ppd_text, f);
  rewind(f);
  ppd = ppdOpen(f);
  fclose(f);
  if (ppd)
  {
    testEnd(true);
  }
  else
  {
    err = ppdLastError(&line);
    testEndMessage(false, "%s on line %d", ppdErrorString(err), line);
    return (1);
  }

  // T18 — Cache creation succeeds.
  testBegin("ppdCacheCreateWithPPD() returns non-NULL");
  pc = ppdCacheCreateWithPPD(ppd);
  if (pc)
  {
    testEnd(true);
  }
  else
  {
    testEnd(false);
    ppdClose(ppd);
    return (1);
  }

  // T19 — OutputBin choices were mapped to pc->bins[].
  testBegin("ppdCacheCreateWithPPD() populates pc->bins (num_bins > 0)");
  testEndMessage(pc->num_bins > 0, "num_bins=%d", pc->num_bins);

  // T20 — InputSlot choices were mapped to pc->sources[].
  testBegin("ppdCacheCreateWithPPD() populates pc->sources (num_sources > 0)");
  testEndMessage(pc->num_sources > 0, "num_sources=%d", pc->num_sources);

  // T21 — MediaType choices were mapped to pc->types[].
  testBegin("ppdCacheCreateWithPPD() populates pc->types (num_types > 0)");
  testEndMessage(pc->num_types > 0, "num_types=%d", pc->num_types);

  // T22 — PageSize entries were converted to pc->sizes[].
  testBegin("ppdCacheCreateWithPPD() populates pc->sizes (num_sizes > 0)");
  testEndMessage(pc->num_sizes > 0, "num_sizes=%d", pc->num_sizes);


  // =========================================================================
  // Group 5: NULL-keyword guards with a valid pc (T23–T28)
  //
  // Covers the second NULL-argument branch of each guard expression, which
  // is distinct from the NULL-pc branch tested in Group 1.
  // =========================================================================

  // T23 — ppdCacheGetBin: `if (!pc || !output_bin)` — output_bin is NULL.
  testBegin("ppdCacheGetBin(valid pc, NULL keyword) returns NULL");
  testEnd(ppdCacheGetBin(pc, NULL) == NULL);

  // T24 — ppdCacheGetOutputBin: `if (!pc || !output_bin)` — output_bin is NULL.
  testBegin("ppdCacheGetOutputBin(valid pc, NULL keyword) returns NULL");
  testEnd(ppdCacheGetOutputBin(pc, NULL) == NULL);

  // T25 — ppdCacheGetSource: `if (!pc || !input_slot)` — input_slot is NULL.
  testBegin("ppdCacheGetSource(valid pc, NULL slot) returns NULL");
  testEnd(ppdCacheGetSource(pc, NULL) == NULL);

  // T26 — ppdCacheGetType: `if (!pc || !media_type)` — media_type is NULL.
  testBegin("ppdCacheGetType(valid pc, NULL type) returns NULL");
  testEnd(ppdCacheGetType(pc, NULL) == NULL);

  // T27 — ppdCacheGetPageSize: `if (!pc || (!job && !keyword))` — both NULL.
  testBegin("ppdCacheGetPageSize(valid pc, NULL job, NULL keyword) returns NULL");
  testEnd(ppdCacheGetPageSize(pc, NULL, NULL, NULL) == NULL);

  // T28 — ppdCacheGetSize2: `if (!pc || !page_size)` — page_size is NULL.
  testBegin("ppdCacheGetSize(valid pc, NULL page_size) returns NULL");
  testEnd(ppdCacheGetSize(pc, NULL) == NULL);


  // =========================================================================
  // Group 6: OutputBin bi-directional lookup (T29–T33)
  //
  // ppdCacheGetBin()       — searches bins[i].ppd OR bins[i].pwg,
  //                          returns bins[i].pwg (the PWG keyword).
  // ppdCacheGetOutputBin() — searches bins[i].pwg only,
  //                          returns bins[i].ppd (the PPD choice name).
  //
  // PPD has: StandardBin → ppdPwgUnppdizeName() → "standard-bin"
  //          FaceUp      → ppdPwgUnppdizeName() → "face-up"
  // =========================================================================

  // T29 — Lookup by PPD choice name; returns the PWG keyword.
  testBegin("ppdCacheGetBin(\"StandardBin\") returns non-NULL PWG name");
  val = ppdCacheGetBin(pc, "StandardBin");
  testEndMessage(val != NULL && !strcmp(val, "standard-bin"),
                 "got \"%s\"", val ? val : "(null)");

  // T30 — Lookup by PWG keyword (same function, different match arm).
  testBegin("ppdCacheGetBin(\"standard-bin\") returns \"standard-bin\"");
  val = ppdCacheGetBin(pc, "standard-bin");
  testEndMessage(val != NULL && !strcmp(val, "standard-bin"),
                 "got \"%s\"", val ? val : "(null)");

  // T31 — Unknown name exhausts the loop and returns NULL.
  testBegin("ppdCacheGetBin(\"NotARealBin\") returns NULL");
  testEnd(ppdCacheGetBin(pc, "NotARealBin") == NULL);

  // T32 — ppdCacheGetOutputBin: PWG keyword → PPD choice name.
  testBegin("ppdCacheGetOutputBin(\"standard-bin\") returns \"StandardBin\"");
  val = ppdCacheGetOutputBin(pc, "standard-bin");
  testEndMessage(val != NULL && !strcmp(val, "StandardBin"),
                 "got \"%s\"", val ? val : "(null)");

  // T33 — Unknown PWG name returns NULL.
  testBegin("ppdCacheGetOutputBin(\"not-a-real-bin\") returns NULL");
  testEnd(ppdCacheGetOutputBin(pc, "not-a-real-bin") == NULL);


  // =========================================================================
  // Group 7: InputSlot bi-directional lookup (T34–T37)
  //
  // ppdCacheGetSource()    — searches sources[i].ppd OR sources[i].pwg,
  //                          returns sources[i].pwg.
  // ppdCacheGetInputSlot() — calls ppd_inputslot_for_keyword() which
  //                          searches sources[i].pwg only,
  //                          returns sources[i].ppd.
  //
  // PPD has: Cassette → hardcoded → "main"
  //          Upper    → hardcoded → "top"
  // =========================================================================

  // T34 — PPD choice name → PWG keyword (ppd field match arm).
  testBegin("ppdCacheGetSource(\"Cassette\") returns \"main\"");
  val = ppdCacheGetSource(pc, "Cassette");
  testEndMessage(val != NULL && !strcmp(val, "main"),
                 "got \"%s\"", val ? val : "(null)");

  // T35 — PWG keyword passed as input → same PWG keyword returned (pwg field match arm).
  testBegin("ppdCacheGetSource(\"main\") returns \"main\"");
  val = ppdCacheGetSource(pc, "main");
  testEndMessage(val != NULL && !strcmp(val, "main"),
                 "got \"%s\"", val ? val : "(null)");

  // T36 — Unknown slot exhausts the loop and returns NULL.
  testBegin("ppdCacheGetSource(\"not-a-real-slot\") returns NULL");
  testEnd(ppdCacheGetSource(pc, "not-a-real-slot") == NULL);

  // T37 — ppdCacheGetInputSlot: PWG keyword → PPD InputSlot choice name.
  testBegin("ppdCacheGetInputSlot(NULL job, \"main\") returns \"Cassette\"");
  val = ppdCacheGetInputSlot(pc, NULL, "main");
  testEndMessage(val != NULL && !strcmp(val, "Cassette"),
                 "got \"%s\"", val ? val : "(null)");


  // =========================================================================
  // Group 8: MediaType bi-directional lookup (T38–T42)
  //
  // ppdCacheGetType()      — searches types[i].ppd OR types[i].pwg,
  //                          returns types[i].pwg.
  // ppdCacheGetMediaType() — searches types[i].pwg only (keyword path),
  //                          returns types[i].ppd.
  //
  // PPD has: Plain → standard_types prefix "Plain" → "stationery"
  //          Gloss → standard_types prefix "Gloss" → "photographic-glossy"
  // =========================================================================

  // T38 — PPD choice name → PWG keyword (ppd field match arm).
  testBegin("ppdCacheGetType(\"Plain\") returns \"stationery\"");
  val = ppdCacheGetType(pc, "Plain");
  testEndMessage(val != NULL && !strcmp(val, "stationery"),
                 "got \"%s\"", val ? val : "(null)");

  // T39 — PWG keyword passed as input → same PWG keyword returned (pwg field match arm).
  testBegin("ppdCacheGetType(\"stationery\") returns \"stationery\"");
  val = ppdCacheGetType(pc, "stationery");
  testEndMessage(val != NULL && !strcmp(val, "stationery"),
                 "got \"%s\"", val ? val : "(null)");

  // T40 — Unknown type exhausts the loop and returns NULL.
  testBegin("ppdCacheGetType(\"not-a-real-type\") returns NULL");
  testEnd(ppdCacheGetType(pc, "not-a-real-type") == NULL);

  // T41 — ppdCacheGetMediaType: PWG keyword → PPD MediaType choice name.
  testBegin("ppdCacheGetMediaType(NULL job, \"stationery\") returns \"Plain\"");
  val = ppdCacheGetMediaType(pc, NULL, "stationery");
  testEndMessage(val != NULL && !strcmp(val, "Plain"),
                 "got \"%s\"", val ? val : "(null)");

  // T42 — ppdCacheGetMediaType: no job + no keyword triggers the
  //       `(!job && !keyword)` guard branch.
  testBegin("ppdCacheGetMediaType(NULL job, NULL keyword) returns NULL");
  testEnd(ppdCacheGetMediaType(pc, NULL, NULL) == NULL);


  // =========================================================================
  // Group 9: ppdCacheGetPageSize() (T43–T46)
  //
  // Lookup order:
  //   1. Direct name scan: ppd_name matches sizes[i].map.ppd or .pwg.
  //   2. Dimension scan via pwgMediaForPWG/Legacy/PPD (keyword path).
  //   3. Custom size range check.
  //   4. Return NULL.
  //
  // The `exact` output flag is set to 1 on path (1) hits.
  // =========================================================================

  // T43 — PPD name direct match: "Letter" hits sizes[i].map.ppd.
  testBegin("ppdCacheGetPageSize(\"Letter\") returns \"Letter\"");
  val = ppdCacheGetPageSize(pc, NULL, "Letter", NULL);
  testEndMessage(val != NULL && !strcmp(val, "Letter"),
                 "got \"%s\"", val ? val : "(null)");

  // T44 — exact flag is set to 1 for a direct name match.
  testBegin("ppdCacheGetPageSize(\"Letter\", &exact) sets exact=1");
  exact = 0;
  val   = ppdCacheGetPageSize(pc, NULL, "Letter", &exact);
  testEndMessage(val != NULL && exact == 1,
                 "val=\"%s\" exact=%d", val ? val : "(null)", exact);

  // T45 — PWG name direct match: "na_letter_8.5x11in" hits sizes[i].map.pwg;
  //        the returned value is the PPD name "Letter".
  testBegin("ppdCacheGetPageSize(\"na_letter_8.5x11in\") returns \"Letter\"");
  val = ppdCacheGetPageSize(pc, NULL, "na_letter_8.5x11in", NULL);
  testEndMessage(val != NULL && !strcmp(val, "Letter"),
                 "got \"%s\"", val ? val : "(null)");

  // T46 — Unknown keyword: pwgMediaForPWG/Legacy/PPD all return NULL → NULL.
  testBegin("ppdCacheGetPageSize(\"NotARealSize\") returns NULL");
  testEnd(ppdCacheGetPageSize(pc, NULL, "NotARealSize", NULL) == NULL);


  // =========================================================================
  // Group 10: ppdCacheGetSize() / ppdCacheGetSize2() (T47–T52)
  //
  // ppdCacheGetSize() is a thin wrapper around ppdCacheGetSize2(pc, name, NULL).
  //
  // ppdCacheGetSize2() code paths:
  //   A. "Custom" or "Custom.*": parse dimensions from the name string,
  //      fill pc->custom_size, return &pc->custom_size.
  //      Bare "Custom" with ppd_size=NULL returns NULL (no dimensions).
  //   B. Scan pc->sizes[] by ppd or pwg name → return &sizes[i].
  //   C. pwgMediaForPPD/Legacy/PWG fallback → fill custom_size, return it.
  //   D. All fail → return NULL.
  // =========================================================================

  // T47 — PPD name in pc->sizes[]: path B, ppd match.
  testBegin("ppdCacheGetSize(\"Letter\") returns non-NULL");
  sz = ppdCacheGetSize(pc, "Letter");
  testEnd(sz != NULL);

  // T48 — PWG name in pc->sizes[]: path B, pwg match.
  testBegin("ppdCacheGetSize(\"na_letter_8.5x11in\") returns non-NULL");
  sz = ppdCacheGetSize(pc, "na_letter_8.5x11in");
  testEnd(sz != NULL);

  // T49 — Custom size in points: "Custom.72x72" → w=72*2540/72=2540 units,
  //        within the 36–1000 pt range set by ParamCustomPageSize.  Path A.
  testBegin("ppdCacheGetSize2(\"Custom.72x72\") returns non-NULL (points)");
  sz = ppdCacheGetSize2(pc, "Custom.72x72", NULL);
  testEnd(sz != NULL);

  // T50 — Custom size in inches: "Custom.1x1in" → 1 inch = 2540 units.  Path A.
  testBegin("ppdCacheGetSize2(\"Custom.1x1in\") returns non-NULL (inches)");
  sz = ppdCacheGetSize2(pc, "Custom.1x1in", NULL);
  testEnd(sz != NULL);

  // T51 — Bare "Custom" with ppd_size=NULL: page_size[6]=='\0' and no ppd_size
  //        to supply dimensions → the function returns NULL.  Path A error branch.
  testBegin("ppdCacheGetSize2(\"Custom\", NULL ppd_size) returns NULL");
  sz = ppdCacheGetSize2(pc, "Custom", NULL);
  testEnd(sz == NULL);

  // T52 — Completely unknown name: not in sizes[], not found by any
  //        pwgMediaFor*() call → path D → NULL.
  testBegin("ppdCacheGetSize(\"NotARealSize\") returns NULL");
  sz = ppdCacheGetSize(pc, "NotARealSize");
  testEnd(sz == NULL);


  // T53 — Foomatic PPD with an empty *OpenUI option must not dereference
  //       option->choices[0] in ppdCacheAssignPresets() (Issue #81).
  testBegin("ppdCacheCreateWithPPD on Foomatic PPD with empty OpenUI option");
  {
    static const char foomatic_empty_opt_ppd[] =
      "*PPD-Adobe: \"4.3\"\n"
      "*FormatVersion: \"4.3\"\n"
      "*FileVersion: \"1.0\"\n"
      "*LanguageVersion: English\n"
      "*LanguageEncoding: ISOLatin1\n"
      "*PCFileName: \"FOOEMPTY.PPD\"\n"
      "*Manufacturer: \"Generic\"\n"
      "*Product: \"(Foomatic Printer)\"\n"
      "*ModelName: \"Generic Foomatic Printer\"\n"
      "*ShortNickName: \"FoomaticPrinter\"\n"
      "*NickName: \"Generic Foomatic Printer Foomatic/foo (recommended)\"\n"
      "*PSVersion: \"(3010.000) 0\"\n"
      "*OpenUI *PageSize/Page Size: PickOne\n"
      "*OrderDependency: 10 AnySetup *PageSize\n"
      "*DefaultPageSize: Letter\n"
      "*PageSize Letter/US Letter: \"<</PageSize[612 792]>>setpagedevice\"\n"
      "*CloseUI: *PageSize\n"
      "*OpenUI *PageRegion/Page Region: PickOne\n"
      "*OrderDependency: 10 AnySetup *PageRegion\n"
      "*DefaultPageRegion: Letter\n"
      "*PageRegion Letter/US Letter: \"<</PageSize[612 792]>>setpagedevice\"\n"
      "*CloseUI: *PageRegion\n"
      "*DefaultImageableArea: Letter\n"
      "*ImageableArea Letter/US Letter: \"18 18 594 774\"\n"
      "*DefaultPaperDimension: Letter\n"
      "*PaperDimension Letter/US Letter: \"612 792\"\n"
      "*OpenUI *AuditEmpty/Empty Option: PickOne\n"
      "*OrderDependency: 20 AnySetup *AuditEmpty\n"
      "*DefaultAuditEmpty: None\n"
      "*CloseUI: *AuditEmpty\n";
    FILE *fp_foo = tmpfile();
    if (!fp_foo)
    {
      testEndMessage(false, "tmpfile() failed");
      return (1);
    }
    fputs(foomatic_empty_opt_ppd, fp_foo);
    rewind(fp_foo);
    ppd_file_t *ppd_foo = ppdOpen(fp_foo);
    fclose(fp_foo);
    ppd_cache_t *pc_foo = ppdCacheCreateWithPPD(ppd_foo);
    testEnd(ppd_foo != NULL && pc_foo != NULL);
    ppdCacheDestroy(pc_foo);
    ppdClose(ppd_foo);
  }


  // =========================================================================
  // Group 11: ppdConvertOptions() ColorModel → print-color-mode (T53–T56)
  //
  // FastGray is the 1-bit mode, so it has to become "bi-level" when the
  // printer supports it and "monochrome" otherwise (issue #91).  Gray
  // stays "monochrome".  T56 uses the marked PPD default instead of an
  // option.
  // =========================================================================

  attrs = ippNew();
  sup_bilevel = ippAddStrings(attrs, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
			      "print-color-mode-supported",
			      (int)(sizeof(bilevel_modes) /
				    sizeof(bilevel_modes[0])),
			      NULL, bilevel_modes);
  sup_mono    = ippAddStrings(attrs, IPP_TAG_PRINTER, IPP_TAG_KEYWORD,
			      "print-color-mode-supported",
			      (int)(sizeof(mono_modes) / sizeof(mono_modes[0])),
			      NULL, mono_modes);

  // T53 — FastGray with bi-level supported.
  testBegin("ppdConvertOptions(ColorModel=FastGray) sends \"bi-level\"");
  val = color_mode_for(ppd, pc, sup_bilevel, "FastGray");
  testEndMessage(!strcmp(val, "bi-level"), "got \"%s\"", val);

  // T54 — FastGray without bi-level support falls back to monochrome.
  testBegin("ppdConvertOptions(ColorModel=FastGray, no bi-level) sends "
	    "\"monochrome\"");
  val = color_mode_for(ppd, pc, sup_mono, "FastGray");
  testEndMessage(!strcmp(val, "monochrome"), "got \"%s\"", val);

  // T55 — Gray is unchanged.
  testBegin("ppdConvertOptions(ColorModel=Gray) sends \"monochrome\"");
  val = color_mode_for(ppd, pc, sup_bilevel, "Gray");
  testEndMessage(!strcmp(val, "monochrome"), "got \"%s\"", val);

  // T56 — No ColorModel option, PPD default FastGray is marked.
  testBegin("ppdConvertOptions(default ColorModel FastGray) sends "
	    "\"bi-level\"");
  ppdMarkDefaults(ppd);
  val = color_mode_for(ppd, pc, sup_bilevel, NULL);
  testEndMessage(!strcmp(val, "bi-level"), "got \"%s\"", val);

  ippDelete(attrs);


  // =========================================================================
  // Group 12: ppdCacheAssignPresets() with resolutions of 2^32 pixels or more
  //           (T57–T62)
  //
  // A choice is ranked by its pixel count (res_x * res_y) against the
  // default's.  65536x65536 is 2^32 pixels: the presets must still rank it
  // as the highest resolution, not divide by a count wrapped to 0.
  // =========================================================================

  // T57–T59 — 65536dpi as a choice: 300dpi is draft, 65536dpi high quality.
  test_resolution_presets("65536dpi choice",
    "*OpenUI *Resolution/Resolution: PickOne\n"
    "*OrderDependency: 20 AnySetup *Resolution\n"
    "*DefaultResolution: 600dpi\n"
    "*Resolution 300dpi/300 DPI: \"<</HWResolution[300 300]>>setpagedevice\"\n"
    "*Resolution 600dpi/600 DPI: \"<</HWResolution[600 600]>>setpagedevice\"\n"
    "*Resolution 65536dpi/65536 DPI: "
    "\"<</HWResolution[65536 65536]>>setpagedevice\"\n"
    "*CloseUI: *Resolution\n",
    "300dpi", "65536dpi");

  // T60–T62 — 65536dpi as the default: 600dpi is draft, the default high.
  test_resolution_presets("65536dpi default",
    "*OpenUI *Resolution/Resolution: PickOne\n"
    "*OrderDependency: 20 AnySetup *Resolution\n"
    "*DefaultResolution: 65536dpi\n"
    "*Resolution 600dpi/600 DPI: \"<</HWResolution[600 600]>>setpagedevice\"\n"
    "*Resolution 65536dpi/65536 DPI: "
    "\"<</HWResolution[65536 65536]>>setpagedevice\"\n"
    "*CloseUI: *Resolution\n",
    "600dpi", "65536dpi");


  // =========================================================================
  // Group 13: ppdCacheGetPageSize() picks the closest size (T63–T65)
  //
  // Sizes within 5 points of the requested size are candidates.  If more
  // than one is, the closest one must win and not just the first one.
  // =========================================================================

  {
    ppd_file_t	*ppd_of;		// Legal + B-Oficio PPD
    ppd_cache_t	*pc_of = NULL;		// Its cache

    // T63 — The cache for the Legal + B-Oficio PPD gets created.
    testBegin("ppdCacheCreateWithPPD(Legal + B-Oficio)");
    if ((f = tmpfile()) != NULL)
    {
      fputs(oficio_ppd_text, f);
      rewind(f);
      ppd_of = ppdOpen(f);
      fclose(f);
    }
    else
      ppd_of = NULL;
    if (ppd_of)
      pc_of = ppdCacheCreateWithPPD(ppd_of);
    testEnd(pc_of != NULL);

    if (pc_of)
    {
      // T64 — B-Oficio requested as a custom size, like PAPPL does.
      testBegin("ppdCacheGetPageSize(\"custom_215.97x355mm_215.97x355mm\") "
		"returns \"B-Oficio\"");
      val = ppdCacheGetPageSize(pc_of, NULL,
				"custom_215.97x355mm_215.97x355mm", NULL);
      testEndMessage(val != NULL && !strcmp(val, "B-Oficio"),
		     "got \"%s\"", val ? val : "(null)");

      // T65 — Legal requested as a custom size still gives Legal.
      testBegin("ppdCacheGetPageSize(\"custom_215.9x355.6mm_215.9x355.6mm\") "
		"returns \"Legal\"");
      val = ppdCacheGetPageSize(pc_of, NULL,
				"custom_215.9x355.6mm_215.9x355.6mm", NULL);
      testEndMessage(val != NULL && !strcmp(val, "Legal"),
		     "got \"%s\"", val ? val : "(null)");

      ppdCacheDestroy(pc_of);
    }
    if (ppd_of)
      ppdClose(ppd_of);
  }


  // =========================================================================
  // Cleanup
  // =========================================================================

  ppdCacheDestroy(pc);
  ppdClose(ppd);

  return (testsPassed ? 0 : 1);
}
