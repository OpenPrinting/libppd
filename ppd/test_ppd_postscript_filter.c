//
// In-tree driver for the PostScript filter integration test.
//
// Licensed under Apache License v2.0.  See the file "LICENSE" for more
// information.
//

#include <ppd/ppd-filter.h>
#include <string.h>


int
main(int argc, char *argv[])
{
  cf_filter_function_t filter;
  cf_filter_universal_parameter_t universal = { 0 };
  void *parameters = NULL;
  int job_canceled = 0;

  if (argc != 8)
  {
    fprintf(stderr, "Usage: %s pdftopdf|pdftops|imagetopdf|universal job-id user title copies options file\n",
            argv[0]);
    return (1);
  }

  if (!strcmp(argv[1], "pdftopdf"))
    filter = ppdFilterPDFToPDF;
  else if (!strcmp(argv[1], "pdftops"))
    filter = ppdFilterPDFToPS;
  else if (!strcmp(argv[1], "imagetopdf"))
    filter = ppdFilterImageToPDF;
  else if (!strcmp(argv[1], "universal"))
  {
    filter = ppdFilterUniversal;
    parameters = &universal;
  }
  else
  {
    fprintf(stderr, "Unknown filter: %s\n", argv[1]);
    return (1);
  }

  return (ppdFilterCUPSWrapper(argc - 1, argv + 1, filter, parameters,
                               &job_canceled));
}
