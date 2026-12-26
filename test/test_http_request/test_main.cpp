#include <http_request.h>
#include <unity.h>

#include <string>

using namespace http_request;

void setUp() {}
void tearDown() {}

namespace {

constexpr size_t kMost = 1000;

State stateOf(const std::string& text) { return check(text, kMost).state; }

// Every shorter piece of the request has to be incomplete, and the whole request complete.
void checkArrival(const std::string& request) {
    for (size_t size = 0; size < request.size(); size++) {
        TEST_ASSERT_TRUE_MESSAGE(stateOf(request.substr(0, size)) == State::Incomplete, request.c_str());
    }
    TEST_ASSERT_TRUE_MESSAGE(stateOf(request) == State::Complete, request.c_str());
    TEST_ASSERT_EQUAL_size_t(request.size(), check(request, kMost).length);
}

}  // namespace

void test_requests_without_a_body() {
    checkArrival("GET / HTTP/1.1\r\n\r\n");
    checkArrival("GET /api/state HTTP/1.1\r\nHost: clock.local\r\nCookie: a=b\r\n\r\n");
    checkArrival("POST /api/logout HTTP/1.1\r\nHost: clock.local\r\n\r\n");
    checkArrival("POST /api/logout HTTP/1.1\r\nContent-Length: 0\r\n\r\n");
}

void test_requests_with_a_body() {
    checkArrival("POST /api/login HTTP/1.1\r\nContent-Type: application/json\r\nContent-Length: 14\r\n\r\n{\"password\":1}");
    checkArrival("PUT /x HTTP/1.1\r\ncontent-length:4\r\nHost: a\r\n\r\n\r\n\r\n");  // the body looks like the end of the headers
}

void test_what_comes_after_the_request_does_not_count() {
    const std::string request = "POST /a HTTP/1.1\r\nContent-Length: 2\r\n\r\n{}";
    const Progress progress = check(request + "GET /b HTTP/1.1\r\n\r\n", kMost);
    TEST_ASSERT_TRUE(progress.state == State::Complete);
    TEST_ASSERT_EQUAL_size_t(request.size(), progress.length);
    TEST_ASSERT_EQUAL_size_t(request.size() - 2, progress.headers);
}

void test_the_body_of_a_get_is_ignored() {
    const std::string headers = "GET / HTTP/1.1\r\nContent-Length: 500\r\nContent-Type: multipart/form-data; boundary=x\r\n\r\n";
    TEST_ASSERT_TRUE(stateOf(headers) == State::Complete);
    TEST_ASSERT_EQUAL_size_t(headers.size(), check(headers + "abc", kMost).length);
}

void test_a_file_is_not_collected() {
    const std::string headers =
        "POST /api/update HTTP/1.1\r\nContent-Length: 450000\r\nContent-Type: multipart/form-data; boundary=x\r\n\r\n";
    TEST_ASSERT_TRUE(stateOf(headers.substr(0, headers.size() - 1)) == State::Incomplete);
    TEST_ASSERT_TRUE(stateOf(headers) == State::FileFollows);
    TEST_ASSERT_TRUE(stateOf(headers + "--x") == State::FileFollows);
    TEST_ASSERT_EQUAL_size_t(headers.size(), check(headers + "--x", kMost).headers);
}

void test_too_big_requests() {
    TEST_ASSERT_TRUE(stateOf("GET /" + std::string(994, 'a')) == State::Incomplete);
    TEST_ASSERT_TRUE(stateOf("GET /" + std::string(995, 'a')) == State::TooBig);
    TEST_ASSERT_TRUE(stateOf("POST / HTTP/1.1\r\nContent-Length: 1000\r\n\r\n") == State::TooBig);
    TEST_ASSERT_TRUE(stateOf("POST / HTTP/1.1\r\nContent-Length: 99999999999999999999999999\r\n\r\n") == State::TooBig);
}

void test_nonsense() {
    TEST_ASSERT_TRUE(stateOf("\r\n\r\n") == State::Complete);
    TEST_ASSERT_TRUE(stateOf(std::string("\0\xff\r\n\r\n", 6)) == State::Complete);
    TEST_ASSERT_TRUE(stateOf("POST / HTTP/1.1\r\nno colon\r\nContent-Length: 5\r\n\r\n") == State::Complete);
    TEST_ASSERT_TRUE(stateOf("POST / HTTP/1.1\r\nContent-Length: -5\r\n\r\n") == State::Complete);
    TEST_ASSERT_TRUE(stateOf("POST / HTTP/1.1\r\nContent-Length:\r\n\r\n") == State::Complete);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_requests_without_a_body);
    RUN_TEST(test_requests_with_a_body);
    RUN_TEST(test_what_comes_after_the_request_does_not_count);
    RUN_TEST(test_the_body_of_a_get_is_ignored);
    RUN_TEST(test_a_file_is_not_collected);
    RUN_TEST(test_too_big_requests);
    RUN_TEST(test_nonsense);
    return UNITY_END();
}
