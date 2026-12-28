#pragma once
#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

inline struct TestHeap {
  unsigned free = 45000, largest = 30000;
  unsigned getFreeHeap() const { return free; }
  unsigned getMaxAllocHeap() const { return largest; }
} ESP;

struct TestReply {
  int status = 200;
  std::string body;
  bool complete = true;
};
struct TestRequest {
  std::string method, url, body;
  std::map<std::string, std::string> headers;
};
inline struct TestHttp {
  std::vector<TestRequest> requests;
  std::vector<TestReply> replies;
} testHttp;

namespace freeink {
class SecureHttpClient {
 public:
  using Callback = std::function<bool(const uint8_t*, size_t)>;
  using AbortCallback = std::function<bool()>;
  void end() {}
  void setInsecure() {}
  void setTimeout(unsigned) {}
  bool begin(const std::string& url) {
    request.url = url;
    return true;
  }
  void addHeader(const char* name, const std::string& value) { request.headers[name] = value; }
  int sendRequest(const char* method, const uint8_t* body, size_t length, const Callback& callback,
                  const AbortCallback& abort = nullptr) {
    request.method = method;
    if (body) request.body.assign(reinterpret_cast<const char*>(body), length);
    if (abort && abort()) return -1;
    const TestReply reply = testHttp.replies.at(testHttp.requests.size());
    testHttp.requests.push_back(request);
    complete = reply.complete;
    if (!reply.body.empty() && !callback(reinterpret_cast<const uint8_t*>(reply.body.data()), reply.body.size())) {
      complete = false;
    }
    return reply.status;
  }
  bool responseComplete() const { return complete; }

 private:
  TestRequest request;
  bool complete = false;
};
}  // namespace freeink
