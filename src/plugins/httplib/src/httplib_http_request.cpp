#include "httplib_http_request.h"
#include "halley/concurrency/concurrent.h"

using namespace Halley;

#ifdef DELETE
#undef DELETE
#endif

namespace {
	std::pair<String, String> parseURL(const String& url)
	{
		const auto protocolDivider = url.find("://");

		const auto pos = url.find('/', protocolDivider == std::string::npos ? 0 : protocolDivider + 3);
		if (pos == std::string::npos) {
			return { url, "/" };
		}

		return { url.substr(0, pos), url.substr(pos) };
	}
}

HTTPLibHTTPRequest::HTTPLibHTTPRequest(HTTPMethod method, const String& url, const HTTPRequestOptions& options)
	: HTTPLibHTTPRequest(method, parseURL(url), options)
{
}

HTTPLibHTTPRequest::HTTPLibHTTPRequest(HTTPMethod method, std::pair<String, String> hostAndPath, const HTTPRequestOptions& options)
	: method(method)
	, host(hostAndPath.first)
	, path(hostAndPath.second)
	, options(options)
{
	progress = [](uint64_t cur, uint64_t total)
	{
		return true;
	};
}

void HTTPLibHTTPRequest::setMethod(HTTPMethod method)
{
	this->method = method;
}

void HTTPLibHTTPRequest::setURL(const String& url)
{
	std::tie(host, path) = parseURL(url);
}

void HTTPLibHTTPRequest::setBody(const String& contentType, const Bytes& data)
{
	this->contentType = contentType;
	body = data;
}

void HTTPLibHTTPRequest::setHeader(const String& headerName, const String& headerValue)
{
	headers.emplace(headerName.cppStr(), headerValue.cppStr());
}

void HTTPLibHTTPRequest::setProgressCallback(std::function<bool(uint64_t, uint64_t)> callback)
{
	progress = callback;
}

String HTTPLibHTTPRequest::getURL() const
{
	return host + "/" + path;
}

bool HTTPLibHTTPRequest::isSameURL(const String& url) const
{
	return std::pair(host, path) == parseURL(url);
}

httplib::Result HTTPLibHTTPRequest::run()
{
	using namespace std::chrono_literals;
	httplib::Client client(host.cppStr());

	if (options.writeTimeoutMs) {
		client.set_write_timeout(1ms * *options.writeTimeoutMs);
	}
	if (options.readTimeoutMs) {
		client.set_read_timeout(1ms * *options.readTimeoutMs);
	}

	if (method == HTTPMethod::GET) {
		return client.Get(path.cppStr(), headers, progress);
	} else if (method == HTTPMethod::POST) {
		return client.Post(path.cppStr(), headers, reinterpret_cast<const char*>(body.data()), body.size(), contentType.cppStr());
	} else if (method == HTTPMethod::PUT) {
		return client.Put(path.cppStr(), headers, reinterpret_cast<const char*>(body.data()), body.size(), contentType.cppStr());
	} else if (method == HTTPMethod::DELETE) {
		return client.Delete(path.cppStr(), headers);
	} else if (method == HTTPMethod::PATCH) {
		return client.Patch(path.cppStr(), headers, reinterpret_cast<const char*>(body.data()), body.size(), contentType.cppStr());
	} else {
		throw Exception("Unknown HTTP method: " + toString(method), HalleyExceptions::Web);
	}
}

Future<std::unique_ptr<HTTPResponse>> HTTPLibHTTPRequest::send()
{
	Promise<std::unique_ptr<HTTPResponse>> promise;
	auto future = promise.getFuture();

	Concurrent::execute(Executors::getImmediate(), [this] () -> HTTPLibHTTPRequest
	{
		return std::move(*this);
	}).then(Executors::getCPU(), [promise = std::move(promise)] (HTTPLibHTTPRequest request) mutable
	{
		doSend(std::move(request), std::move(promise));
	});

	return future;
}

void HTTPLibHTTPRequest::doSend(HTTPLibHTTPRequest request, Promise<std::unique_ptr<HTTPResponse>> promise)
{
	constexpr static int maxAttempts = 3;
	constexpr static int maxRedirects = 5;
	int nAttempts = 1;
	int nRedirects = 0;

	auto isRedirect = [&](int code)
	{
		return code == 301 || code == 302 || code == 307 || code == 308;
	};

	for (int i = 0; true; ++i) {
		auto response = HTTPLibHTTPResponse(request.run());

		// Try again
		if (response.getResponseCode() == 0 && nAttempts < maxAttempts) {
			++nAttempts;
			continue;
		}

		// Redirect
		if (isRedirect(response.getResponseCode()) && nRedirects < maxRedirects
			&& !response.getRedirectLocation().isEmpty() && !request.isSameURL(response.getRedirectLocation())) {
			++nRedirects;
			nAttempts = 1;
			request.setURL(response.getRedirectLocation());
			continue;
		}

		// Done
		promise.setValue(std::make_unique<HTTPLibHTTPResponse>(std::move(response)));
		return;
	}
}

HTTPLibHTTPResponse::HTTPLibHTTPResponse(httplib::Result result)
{
	if (result) {
		responseCode = result->status;
		body = Bytes(std::begin(result->body), std::end(result->body));
		if (responseCode == 301 || responseCode == 302 || responseCode == 307 || responseCode == 308) {
			if (result->has_header("Location")) {
				location = result->get_header_value("Location");
			}
		}
	} else {
		responseCode = 0;
	}
}

int HTTPLibHTTPResponse::getResponseCode() const
{
	return responseCode;
}

const Bytes& HTTPLibHTTPResponse::getBody() const
{
	return body;
}

Bytes HTTPLibHTTPResponse::moveBody()
{
	return std::move(body);
}

String HTTPLibHTTPResponse::getRedirectLocation()
{
	return location;
}
