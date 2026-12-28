#include <ArduinoJson.h>
#include <SecureHttpClient.h>
#include <gtest/gtest.h>

#include "network/BookOrbitClient.h"

namespace {
using Result = BookOrbitClient::Result;

const BookOrbitClient::Account ACCOUNT{"https://books.test:8446", "reader", "0123456789abcdef0123456789abcdef"};
const BookOrbitClient::Position POSITION{std::string(32, 'a'), "/body/DocFragment[3]/body/p[2]/text().0", 0.4f,
                                         "X4 Classic", "crossink-test"};

std::string remoteAt(float percentage) {
  return "{\"document\":\"" + POSITION.document + "\",\"percentage\":" + std::to_string(percentage) +
         ",\"progress\":\"x\",\"device\":\"phone\"}";
}

class BookOrbit : public ::testing::Test {
 protected:
  void SetUp() override {
    testHttp = {};
    ESP = {};
  }
};

TEST_F(BookOrbit, AddsSchemeAndApiPathToTheServerAddress) {
  EXPECT_EQ(BookOrbitClient::apiBase("192.168.1.5:3000"), "http://192.168.1.5:3000/api/v1/koreader");
  EXPECT_EQ(BookOrbitClient::apiBase("https://books.test/"), "https://books.test/api/v1/koreader");
  EXPECT_EQ(BookOrbitClient::apiBase("https://books.test/api/v1/koreader/"), "https://books.test/api/v1/koreader");
  EXPECT_EQ(BookOrbitClient::apiBase("https://books.test/api/v1"), "https://books.test/api/v1/koreader");
  EXPECT_EQ(BookOrbitClient::apiBase(""), "");
}

// BookOrbit rejects a progress upload that carries any field it does not know.
TEST_F(BookOrbit, UploadsOnlyTheFieldsBookOrbitAccepts) {
  testHttp.replies = {{200, "{}"}};
  EXPECT_EQ(BookOrbitClient::send(ACCOUNT, POSITION, false), Result::OK);
  ASSERT_EQ(testHttp.requests.size(), 1U);
  const auto& request = testHttp.requests[0];
  EXPECT_EQ(request.method, "PUT");
  EXPECT_EQ(request.url, "https://books.test:8446/api/v1/koreader/syncs/progress");
  EXPECT_EQ(request.headers.at("x-auth-user"), "reader");
  EXPECT_EQ(request.headers.at("x-auth-key"), ACCOUNT.key);
  EXPECT_EQ(request.headers.at("Content-Type"), "application/json");

  JsonDocument body;
  ASSERT_FALSE(deserializeJson(body, request.body));
  EXPECT_EQ(body.size(), 5U);
  EXPECT_EQ(body["document"].as<std::string>(), POSITION.document);
  EXPECT_EQ(body["progress"].as<std::string>(), POSITION.xpath);
  EXPECT_FLOAT_EQ(body["percentage"].as<float>(), 0.4f);
  EXPECT_EQ(body["device"].as<std::string>(), "X4 Classic");
  EXPECT_EQ(body["device_id"].as<std::string>(), "crossink-test");
}

TEST_F(BookOrbit, ReportsWhyAnUploadFailed) {
  const std::pair<int, Result> cases[] = {
      {201, Result::OK},          {404, Result::NOT_IN_LIBRARY}, {401, Result::AUTH_FAILED},
      {403, Result::AUTH_FAILED}, {500, Result::SERVER_ERROR},   {-1, Result::NETWORK_ERROR},
  };
  for (const auto& [status, expected] : cases) {
    testHttp = {};
    testHttp.replies = {{status, ""}};
    EXPECT_EQ(BookOrbitClient::send(ACCOUNT, POSITION, false), expected) << status;
    EXPECT_EQ(BookOrbitClient::lastHttpCode, status);
  }
}

TEST_F(BookOrbit, TreatsAnIncompleteAcknowledgementAsNotSent) {
  testHttp.replies = {{200, "{}", false}};
  EXPECT_EQ(BookOrbitClient::send(ACCOUNT, POSITION, false), Result::NETWORK_ERROR);
}

TEST_F(BookOrbit, ForwardOnlyLeavesAFurtherPositionAlone) {
  testHttp.replies = {{200, remoteAt(0.6f)}};
  EXPECT_EQ(BookOrbitClient::send(ACCOUNT, POSITION, true), Result::ALREADY_AHEAD);
  ASSERT_EQ(testHttp.requests.size(), 1U);
  EXPECT_EQ(testHttp.requests[0].method, "GET");
  EXPECT_EQ(testHttp.requests[0].url, "https://books.test:8446/api/v1/koreader/syncs/progress/" + POSITION.document);
}

TEST_F(BookOrbit, ForwardOnlyUploadsWhenTheReaderIsFurther) {
  testHttp.replies = {{200, remoteAt(0.2f)}, {200, "{}"}};
  EXPECT_EQ(BookOrbitClient::send(ACCOUNT, POSITION, true), Result::OK);
  ASSERT_EQ(testHttp.requests.size(), 2U);
  EXPECT_EQ(testHttp.requests[1].method, "PUT");
}

// BookOrbit answers an empty object for a book it has no position for.
TEST_F(BookOrbit, ForwardOnlyUploadsWhenBookOrbitHasNoPosition) {
  testHttp.replies = {{200, "{}"}, {200, "{}"}};
  EXPECT_EQ(BookOrbitClient::send(ACCOUNT, POSITION, true), Result::OK);
  EXPECT_EQ(testHttp.requests.size(), 2U);
}

TEST_F(BookOrbit, ForwardOnlyNeverUploadsWithoutReadingTheServerFirst) {
  for (const auto& reply :
       {TestReply{500, ""}, TestReply{200, "<html>"}, TestReply{200, "{}", false}, TestReply{401, ""}}) {
    testHttp = {};
    testHttp.replies = {reply};
    EXPECT_NE(BookOrbitClient::send(ACCOUNT, POSITION, true), Result::OK);
    EXPECT_EQ(testHttp.requests.size(), 1U);
  }
}

TEST_F(BookOrbit, RefusesToConnectOnALowHeap) {
  ESP.free = 20000;
  EXPECT_EQ(BookOrbitClient::send(ACCOUNT, POSITION, false), Result::LOW_MEMORY);
  EXPECT_TRUE(testHttp.requests.empty());
}

TEST_F(BookOrbit, StopsWhenTheCallerRunsOutOfTime) {
  EXPECT_EQ(
      BookOrbitClient::send(ACCOUNT, POSITION, false, [](void*) { return true; }, nullptr), Result::NETWORK_ERROR);
  EXPECT_TRUE(testHttp.requests.empty());
}

TEST_F(BookOrbit, SendsNothingWithoutAnAccount) {
  EXPECT_EQ(BookOrbitClient::send({}, POSITION, false), Result::NOT_SENT);
  EXPECT_TRUE(testHttp.requests.empty());
}
}  // namespace
