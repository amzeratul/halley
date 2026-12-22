#pragma once
#include <halley/api/web_api.h>
#include "../contrib/cpp-httplib/httplib.h"

namespace Halley {

	class HTTPLibHTTPRequest : public HTTPRequest {
	public:
		HTTPLibHTTPRequest(HTTPLibHTTPRequest&& other) = default;
		HTTPLibHTTPRequest(HTTPMethod method, const String& url, const HTTPRequestOptions& options);
		HTTPLibHTTPRequest(HTTPMethod method, std::pair<String, String> hostAndPath, const HTTPRequestOptions& options);

		HTTPLibHTTPRequest& operator=(HTTPLibHTTPRequest&& other) = default;

		void setMethod(HTTPMethod method);
		void setURL(const String& url);
		void setBody(const String& contentType, const Bytes& data) override;
		void setHeader(const String& headerName, const String& headerValue) override;
		void setProgressCallback(std::function<bool(uint64_t current, uint64_t total)> callback) override;

		String getURL() const;
		bool isSameURL(const String& url) const;
		
		Future<std::unique_ptr<HTTPResponse>> send() override;

	private:
		httplib::Headers headers;
		httplib::DownloadProgress progress;

		HTTPMethod method;
		String host;
		String path;
		String contentType;
		Bytes body;
		HTTPRequestOptions options;

		httplib::Result run();

		static void doSend(HTTPLibHTTPRequest request, Promise<std::unique_ptr<HTTPResponse>> promise);
	};

	
	class HTTPLibHTTPResponse : public HTTPResponse {
	public:
		HTTPLibHTTPResponse(httplib::Result result);

		int getResponseCode() const override;
		const Bytes& getBody() const override;
		Bytes moveBody() override;
		String getRedirectLocation() override;

	private:
		int responseCode;
		Bytes body;
		String location;
	};
}
