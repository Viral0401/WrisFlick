#include <gtest/gtest.h>

#include "wrisflick/wrisflick.h"

TEST(Api, LibraryVersionMatchesHeader) {
  EXPECT_EQ(wf_api_version(), static_cast<uint32_t>(WF_API_VERSION));
}
