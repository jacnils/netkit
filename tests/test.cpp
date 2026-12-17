#include <iostream>
#include <fstream>
#include <netkit/netkit.hpp>
#include <netkit/c/netkit.h>
#define CATCH_CONFIG_MAIN
#include <catch2/catch_test_macros.hpp>
#include <set>

TEST_CASE("Ensure addr works", "[sock_addr]") {
	netkit::socket::addr addr("google.com", 443, netkit::socket::addr_type::hostname);
	REQUIRE(addr.get_hostname() == "google.com");
	REQUIRE(addr.get_ip().empty() == false);
	REQUIRE(addr.get_port() == 443);
	REQUIRE(addr.is_file_path() == false);

	netkit::socket::addr addr2("/tmp/socket");
	REQUIRE(addr2.get_path().string() == "/tmp/socket");
	REQUIRE(addr2.is_file_path() == true);
}

TEST_CASE("Ensure network utility functions work", "[network_utility]") {
	std::string valid_v4 = "1.0.1.0";
	std::string invalid_v4 = "999.0.0.1";
	std::string valid_v6 = "2001:0db8:85a3:0000:0000:8a2e:0370:7334";
	std::string invalid_v6 = "2001:0db8:85a3:0000:0000:8a2e:0370:zzzz";
	REQUIRE(netkit::network::is_ipv4(valid_v4) == true);
	REQUIRE(netkit::network::is_ipv4(invalid_v4) == false);
	REQUIRE(netkit::network::is_ipv6(valid_v6) == true);
	REQUIRE(netkit::network::is_ipv6(invalid_v6) == false);
	REQUIRE(netkit::network::is_valid_port(80) == true);
	REQUIRE(netkit::network::is_valid_port(70000) == false);
}
TEST_CASE("Ensure general utility functions work", "[utility]") {
	REQUIRE(netkit::utility::convert_unix_millis_to_gmt(1700000000000) == "Tue, 14 Nov 2023 22:13:20 GMT");
	REQUIRE(netkit::utility::generate_random_string().length() == 64);
	REQUIRE(netkit::utility::generate_random_string(256).length() == 256);

	std::set<std::string> generated_strings;
	for (int i = 0; i < 10000; i++) {
		std::string rand_str = netkit::utility::generate_random_string(32);
		REQUIRE(generated_strings.find(rand_str) == generated_strings.end());
		generated_strings.insert(rand_str);
	}

	std::unordered_map<std::string, std::string> fields = netkit::utility::parse_fields("key1=value1&key2=value2&key3=value3");
	REQUIRE(fields.size() == 3);
	REQUIRE(fields["key1"] == "value1");
	REQUIRE(fields["key2"] == "value2");
	REQUIRE(fields["key3"] == "value3");

	std::unordered_map<std::string, std::string> fields2 = netkit::utility::parse_fields("key1=value1&key2=&=value3&key4=value4&&key5=value5");
	REQUIRE(fields2.size() == 5);
	REQUIRE(fields2["key1"] == "value1");
	REQUIRE(fields2["key2"].empty());
	REQUIRE(fields2["key4"] == "value4");
	REQUIRE(fields2["key5"] == "value5");

	std::unordered_map<std::string, std::string> content_types = {
		{".html", "text/html"},
		{".css", "text/css"},
		{".js", "text/javascript"},
		{".png", "image/png"},
		{".jpg", "image/jpeg"},
		{".jpeg", "image/jpeg"},
		{".gif", "image/gif"},
		{".txt", "text/plain"},
		{".json", "application/json"},
		{".xml", "application/xml"},
		{".pdf", "application/pdf"},
	};
	for (const auto& [ext, expected_type] : content_types) {
		REQUIRE(netkit::utility::get_appropriate_content_type(ext) == expected_type);
	}

	REQUIRE(netkit::utility::url_encode("hello world!") == "hello%20world%21");
	REQUIRE(netkit::utility::url_decode("hello%20world%21") == "hello world!");

	std::string original = "This is a test! 1234 ~`!@#$%^&*()_+-={}|[]\\:\";'<>?,./";
	std::string encoded = netkit::utility::url_encode(original);
	std::string decoded = netkit::utility::url_decode(encoded);

	REQUIRE(decoded == original);

	std::string encoded_encoded = netkit::utility::url_encode(encoded);
	REQUIRE(encoded_encoded != encoded);
	REQUIRE(netkit::utility::url_decode(encoded_encoded) == encoded);
	REQUIRE(netkit::utility::url_decode(netkit::utility::url_decode(encoded_encoded)) == original);

	auto output = netkit::utility::get_standard_cache_location();
#ifdef NETKIT_WINDOWS
	REQUIRE(output.find(std::getenv("LOCALAPPDATA")) != std::string::npos);
#elif defined(NETKIT_MACOS)
	REQUIRE(output.find("Library/Caches") != std::string::npos);
#else
	REQUIRE(output.find(".cache") != std::string::npos);
#endif

	std::string chunked_http = "4\r\nWiki\r\n5\r\npedia\r\nE\r\n in\r\n\r\nchunks.\r\n0\r\n\r\n";

	REQUIRE(netkit::utility::decode_chunked(chunked_http) == "Wikipedia in\r\n\r\nchunks.");

	std::stringstream ss;
	netkit::utility::write_string(ss, "Hello, World!");
	REQUIRE(netkit::utility::read_string(ss) == "Hello, World!");

	ss = {};
	int32_t int_val = 123456789;
	netkit::utility::write(ss, int_val);
	ss.seekg(0);
	int32_t int_val_read;
	netkit::utility::read(ss, int_val_read);
	REQUIRE(int_val == int_val_read);

	std::vector<uint8_t> data = {'A', 'B', 'C', 'D', 'E', 'F'};
	std::string b64_encoded = netkit::utility::encode_base64(data);
	REQUIRE(b64_encoded == "QUJDREVG");

	std::vector<uint8_t> b64_decoded = netkit::utility::decode_base64(b64_encoded);
	REQUIRE(b64_decoded == data);

	std::string to_split = "one,two,three,four,five";
	auto tokens = netkit::utility::split(to_split, ",");
	REQUIRE(tokens.size() == 5);
	REQUIRE(tokens[0] == "one");
	REQUIRE(tokens[1] == "two");
	REQUIRE(tokens[2] == "three");
	REQUIRE(tokens[3] == "four");
	REQUIRE(tokens[4] == "five");
	std::string joined = netkit::utility::join(tokens, ",");
	REQUIRE(joined == to_split);
}

std::vector<std::byte> to_bytes(const std::string& s) {
	std::vector<std::byte> out(s.size());
	std::memcpy(out.data(), s.data(), s.size());
	return out;
}

auto make_stream(const std::string& str) {
	return netkit::stream::memory_stream{to_bytes(str)};
}

TEST_CASE("Writing to a stream from a body") {
	auto stream = make_stream("");

	netkit::body::buffer_body body("test string");

	stream.write_all(body);

	auto string = stream.read_all_string();

	REQUIRE(string == "test string");

	body.set("test string 2");

	REQUIRE(stream.read_all_string() != "test string 2");

	stream.write_all(body);

	REQUIRE(stream.read_all_string() == "test string 2");
	REQUIRE(stream.read_all_string().empty());
}

TEST_CASE("Chunked body decoding", "[chunked]") {
	std::string input =
		"4\r\nWiki\r\n"
		"5\r\npedia\r\n"
		"0\r\n\r\n";

	auto stream = make_stream(input);
	netkit::body::chunked_body body(stream);

	char buffer[1024];
	std::string output;

	while (true) {
		auto result = body.read(buffer, sizeof(buffer));

		if (result.get_status() == netkit::body::read_status::eof)
			break;

		REQUIRE(result.get_status() == netkit::body::read_status::ok);
		output.append(buffer, result.get_bytes_read());
	}

	REQUIRE(output == "Wikipedia");
}

TEST_CASE("Chunked body with small reads", "[chunked]") {
	std::string input =
		"5\r\nHello\r\n"
		"6\r\n World\r\n"
		"0\r\n\r\n";

	auto stream = make_stream(input);
	netkit::body::chunked_body body(stream);

	char buffer[3];
	std::string output;

	while (true) {
		auto result = body.read(buffer, sizeof(buffer));

		if (result.get_status() == netkit::body::read_status::eof)
			break;

		REQUIRE(result.get_status() == netkit::body::read_status::ok);
		output.append(buffer, result.get_bytes_read());
	}

	REQUIRE(output == "Hello World");
}


TEST_CASE("Chunked body empty payload", "[chunked]") {
	std::string input =
		"0\r\n\r\n";

	auto stream = make_stream(input);
	netkit::body::chunked_body body(stream);

	char buffer[64];

	auto result = body.read(buffer, sizeof(buffer));

	REQUIRE(result.get_status() == netkit::body::read_status::eof);
	REQUIRE(result.get_bytes_read() == 0);
}


TEST_CASE("Chunked body multiple chunks", "[chunked]") {
	std::string input =
		"1\r\na\r\n"
		"1\r\nb\r\n"
		"1\r\nc\r\n"
		"1\r\nd\r\n"
		"0\r\n\r\n";

	auto stream = make_stream(input);
	netkit::body::chunked_body body(stream);

	char buffer[16];
	std::string output;

	while (true) {
		auto result = body.read(buffer, sizeof(buffer));

		if (result.get_status() == netkit::body::read_status::eof)
			break;

		REQUIRE(result.get_status() == netkit::body::read_status::ok);
		output.append(buffer, result.get_bytes_read());
	}

	REQUIRE(output == "abcd");
}


TEST_CASE("Chunked body large chunk", "[chunked]") {
	std::string payload(10000, 'A');

	std::stringstream size;
	size << std::hex << payload.size();

	std::string input =
		size.str() + "\r\n" +
		payload + "\r\n"
		"0\r\n\r\n";

	auto stream = make_stream(input);
	netkit::body::chunked_body body(stream);

	char buffer[512];
	std::string output;

	while (true) {
		auto result = body.read(buffer, sizeof(buffer));

		if (result.get_status() == netkit::body::read_status::eof)
			break;

		REQUIRE(result.get_status() == netkit::body::read_status::ok);
		output.append(buffer, result.get_bytes_read());
	}

	REQUIRE(output == payload);
}


TEST_CASE("Chunked body invalid chunk size", "[chunked]") {
	std::string input =
		"ZZZ\r\n"
		"hello\r\n"
		"0\r\n\r\n";

	auto stream = make_stream(input);
	netkit::body::chunked_body body(stream);

	char buffer[64];

	auto result = body.read(buffer, sizeof(buffer));

	REQUIRE(result.get_status() == netkit::body::read_status::error);
}


TEST_CASE("Chunked body missing chunk terminator", "[chunked]") {
	std::string input =
		"5\r\n"
		"hello"
		"0\r\n\r\n";

	auto stream = make_stream(input);
	netkit::body::chunked_body body(stream);

	char buffer[64];

	auto result = body.read(buffer, sizeof(buffer));

	REQUIRE(result.get_status() == netkit::body::read_status::ok);

	result = body.read(buffer, sizeof(buffer));

	REQUIRE(result.get_status() == netkit::body::read_status::error);
}


TEST_CASE("Chunked body chunk extensions", "[chunked]") {
	std::string input =
		"4;name=value\r\n"
		"Wiki\r\n"
		"0\r\n\r\n";

	auto stream = make_stream(input);
	netkit::body::chunked_body body(stream);

	char buffer[64];
	std::string output;

	while (true) {
		auto result = body.read(buffer, sizeof(buffer));

		if (result.get_status() == netkit::body::read_status::eof)
			break;

		REQUIRE(result.get_status() == netkit::body::read_status::ok);
		output.append(buffer, result.get_bytes_read());
	}

	REQUIRE(output == "Wiki");
}

class memory_body : public netkit::body::basic_body {
public:
	explicit memory_body(
		std::string data,
		std::size_t chunk_size
	)
		: data_(std::move(data)),
		  chunk_size_(chunk_size)
	{}

	netkit::body::read_result read(char* buffer, std::size_t max_bytes) noexcept override {
		if (offset_ >= data_.size()) {
			return {
				netkit::body::read_status::eof,
				0
			};
		}

		auto remaining = data_.size() - offset_;

		auto amount = std::min({
			remaining,
			max_bytes,
			chunk_size_
		});

		std::memcpy(
			buffer,
			data_.data() + offset_,
			amount
		);

		offset_ += amount;

		return {
			netkit::body::read_status::ok,
			amount
		};
	}

	[[nodiscard]] std::optional<std::size_t> size() const override {
		return data_.size();
	}

	bool rewind() override {
		offset_ = 0;
		return true;
	}

private:
	std::string data_;
	std::size_t offset_{0};
	std::size_t chunk_size_;
};

TEST_CASE("multipart headers split across reads") {
	std::string input =
		"--boundary\r\n"
		"Content-Disposition: form-data; name=\"x\"; filename=\"test.txt\"\r\n"
		"Content-Type: text/plain\r\n"
		"\r\n"
		"hello world\r\n"
		"--boundary--\r\n";

	memory_body body(input, 1);

	netkit::http::utility::multipart_reader reader(
		body,
		"boundary"
	);

	netkit::http::utility::multipart_part part;

	REQUIRE(reader.next(part));

	REQUIRE(part.name == "x");
	REQUIRE(part.filename == "test.txt");
	REQUIRE(part.content_type == "text/plain");

	char buffer[64];
	std::string output;

	while (true) {
		auto result = part.data->read(buffer, sizeof(buffer));

		REQUIRE(
			result.get_status() != netkit::body::read_status::error
		);

		if (result.get_status() == netkit::body::read_status::eof)
			break;

		output.append(
			buffer,
			result.get_bytes_read()
		);
	}

	REQUIRE(output == "hello world");
}

TEST_CASE("multipart multiple parts") {
	std::string input =
		"--boundary\r\n"
		"Content-Disposition: form-data; name=\"first\"\r\n"
		"\r\n"
		"hello\r\n"
		"--boundary\r\n"
		"Content-Disposition: form-data; name=\"second\"\r\n"
		"\r\n"
		"world\r\n"
		"--boundary--\r\n";

	memory_body body(input, 1);

	netkit::http::utility::multipart_reader reader(
		body,
		"boundary"
	);

	netkit::http::utility::multipart_part part;

	REQUIRE(reader.next(part));
	REQUIRE(part.name == "first");
	REQUIRE(part.data->read_all() == "hello");

	REQUIRE(reader.next(part));
	REQUIRE(part.name == "second");
	REQUIRE(part.data->read_all() == "world");

	REQUIRE_FALSE(reader.next(part));
}

TEST_CASE("multipart binary data") {
	std::string binary{
		'\0',
		'\xff',
		'\x01',
		'h',
		'e',
		'l',
		'l',
		'o'
	};

	std::string input =
		"--boundary\r\n"
		"Content-Disposition: form-data; name=\"file\"; filename=\"test.bin\"\r\n"
		"Content-Type: application/octet-stream\r\n"
		"\r\n" +
		binary +
		"\r\n--boundary--\r\n";

	memory_body body(input, 1);

	netkit::http::utility::multipart_reader reader(
		body,
		"boundary"
	);

	netkit::http::utility::multipart_part part;

	REQUIRE(reader.next(part));

	REQUIRE(part.filename == "test.bin");
	REQUIRE(part.content_type == "application/octet-stream");
	REQUIRE(part.data->read_all() == binary);
}
TEST_CASE("HTTP header_name is case-insensitive") {
	netkit::http::header_name a("Content-Type");
	netkit::http::header_name b("content-type");
	netkit::http::header_name c("Content-Length");

	REQUIRE(a == b);
	REQUIRE_FALSE(a == c);
	REQUIRE(a == std::string_view{"CONTENT-TYPE"});
	REQUIRE(a.value() == "content-type");
	REQUIRE_FALSE(a.empty());
	REQUIRE(netkit::http::header_name{}.empty());
}

TEST_CASE("HTTP headers container add/find/contains") {
	netkit::http::headers h;

	h.add("Content-Type", "text/plain");
	h.add("X-Custom", "value1");

	REQUIRE(h.size() == 2);
	REQUIRE(h.contains("content-type"));
	REQUIRE(h.contains("X-CUSTOM"));
	REQUIRE_FALSE(h.contains("missing-header"));

	REQUIRE(h.value("content-type") == "text/plain");
	REQUIRE(h.value("missing-header").empty());

	auto* found = h.find("x-custom");
	REQUIRE(found != nullptr);
	REQUIRE(found->value == "value1");

	netkit::http::headers copy(h);
	REQUIRE(copy.size() == h.size());
	REQUIRE(copy.value("content-type") == "text/plain");
}

TEST_CASE("HTTP response headers are serialized once without caller Content-Length") {
	const std::vector<netkit::http::server::header> response_headers{
		{"X-Trace", "first"},
		{"Content-Length", "999"},
		{"x-trace", "second"},
		{"content-length", "1000"},
	};

	REQUIRE(netkit::http::server::detail::serialize_response_headers(response_headers) ==
		"X-Trace: first\r\nx-trace: second\r\n");
}

TEST_CASE("DNS record data equality operators") {
	netkit::dns::cname_record_data a{"example.com"};
	netkit::dns::cname_record_data b{"example.com"};
	netkit::dns::cname_record_data c{"other.com"};

	REQUIRE(a == b);
	REQUIRE_FALSE(a == c);

	netkit::dns::mx_record_data m1{10, "mail.example.com"};
	netkit::dns::mx_record_data m2{10, "mail.example.com"};
	netkit::dns::mx_record_data m3{20, "mail.example.com"};

	REQUIRE(m1 == m2);
	REQUIRE_FALSE(m1 == m3);
}

TEST_CASE("DNS record serialize/deserialize round-trip") {
	netkit::dns::record rec;
	rec.name = "example.com";
	rec.type = netkit::dns::record_type::CNAME;
	rec.record_class = 1;
	rec.ttl = 300;
	rec.data = netkit::dns::cname_record_data{"target.example.com"};

	std::stringstream ss;
	rec.serialize(ss);

	ss.seekg(0);
	netkit::dns::record parsed = netkit::dns::record::deserialize(ss);

	REQUIRE(parsed.name == rec.name);
	REQUIRE(parsed.type == rec.type);
	REQUIRE(parsed.record_class == rec.record_class);
	REQUIRE(parsed.ttl == rec.ttl);
	REQUIRE(std::holds_alternative<netkit::dns::cname_record_data>(parsed.data));
	REQUIRE(std::get<netkit::dns::cname_record_data>(parsed.data) ==
		std::get<netkit::dns::cname_record_data>(rec.data));
}

TEST_CASE("DNS query_builder produces a well-formed query packet") {
	netkit::dns::query_builder qb(1234);
	qb.add_question("example.com", netkit::dns::record_type::A, 1);

	const auto& packet = qb.build();

	REQUIRE(packet.size() == 29);

	/* header: id, flags, qdcount, then three zeroed 16-bit counts */
	REQUIRE(packet[0] == 0x04);
	REQUIRE(packet[1] == 0xD2);
	REQUIRE(packet[2] == 0x01); /* recursion desired by default */
	REQUIRE(packet[3] == 0x00);
	REQUIRE(packet[4] == 0x00);
	REQUIRE(packet[5] == 0x01); /* one question */

	for (int i = 6; i < 12; ++i) {
		REQUIRE(packet[i] == 0);
	}

	/* question: encoded name, then qtype/qclass */
	REQUIRE(packet[12] == 7);
	REQUIRE(std::string(packet.begin() + 13, packet.begin() + 20) == "example");
	REQUIRE(packet[20] == 3);
	REQUIRE(std::string(packet.begin() + 21, packet.begin() + 24) == "com");
	REQUIRE(packet[24] == 0x00); /* name terminator */

	REQUIRE(packet[25] == 0x00);
	REQUIRE(packet[26] == 0x01); /* qtype A */
	REQUIRE(packet[27] == 0x00);
	REQUIRE(packet[28] == 0x01); /* qclass IN */
}

TEST_CASE("DNS query_builder honors recursion desired flag") {
	netkit::dns::query_builder qb(1);

	qb.set_recursion_desired(false);
	REQUIRE(qb.build()[2] == 0x00);
	REQUIRE(qb.build()[3] == 0x00);

	qb.set_recursion_desired(true);
	REQUIRE(qb.build()[2] == 0x01);
	REQUIRE(qb.build()[3] == 0x00);
}

TEST_CASE("DNS nameserver_list validates and stores addresses") {
	REQUIRE_THROWS_AS(netkit::dns::nameserver_list(std::vector<std::string>{}, std::vector<std::string>{}), netkit::parsing_error);

	netkit::dns::nameserver_list list({"1.1.1.1", "1.0.0.1"}, {"2606:4700:4700::1111"});

	REQUIRE(list.contains_ipv4());
	REQUIRE(list.contains_ipv6());
	REQUIRE(list.get_ipv4().size() == 2);
	REQUIRE(list.get_ipv4()[0].ip == "1.1.1.1");
	REQUIRE(list.get_ipv6()[0].ip == "2606:4700:4700::1111");

	netkit::dns::nameserver_list v4_only({"8.8.8.8"}, {});

	REQUIRE(v4_only.contains_ipv4());
	REQUIRE_FALSE(v4_only.contains_ipv6());
	REQUIRE_THROWS_AS(v4_only.get_ipv6(), netkit::parsing_error);

	v4_only.push_back_v6("2001:4860:4860::8888");
	REQUIRE(v4_only.contains_ipv6());
}

TEST_CASE("IO cancellation_token and cancellation_source") {
	netkit::io::cancellation_token token;
	REQUIRE_FALSE(token.is_cancelled());

	token.cancel();
	REQUIRE(token.is_cancelled());

	token.reset();
	REQUIRE_FALSE(token.is_cancelled());

	netkit::io::cancellation_source source;
	auto shared_token = source.get_token();

	REQUIRE_FALSE(source.is_cancelled());
	REQUIRE_FALSE(shared_token->is_cancelled());

	source.cancel();

	REQUIRE(source.is_cancelled());
	REQUIRE(shared_token->is_cancelled());
}

TEST_CASE("stream::utility::read_until reads up to a delimiter") {
	auto stream = make_stream("hello\r\nworld");

	auto [line, overflow] = netkit::stream::read_until(stream, "\r\n");

	REQUIRE(line == "hello");
	REQUIRE(overflow == "world");
}

TEST_CASE("socket::opt bitwise operators combine and test flags") {
	using netkit::socket::opt;

	opt combined = opt::reuse_addr | opt::no_delay;

	REQUIRE(combined & opt::reuse_addr);
	REQUIRE(combined & opt::no_delay);
	REQUIRE_FALSE(combined & opt::keep_alive);
}

TEST_CASE("multipart_part_body reads the current part's data") {
	std::string input =
		"--boundary\r\n"
		"Content-Disposition: form-data; name=\"field\"\r\n"
		"\r\n"
		"payload data\r\n"
		"--boundary--\r\n";

	memory_body body(input, 1024);

	netkit::http::utility::multipart_reader reader(body, "boundary");
	netkit::http::utility::multipart_part part;

	REQUIRE(reader.next(part));
	REQUIRE(part.name == "field");

	/* part.data is a netkit::body::multipart_part_body under the hood */
	REQUIRE(part.data->read_all() == "payload data");
}

TEST_CASE("network::get_interfaces returns at least one interface") {
	auto interfaces = netkit::network::get_interfaces();
	REQUIRE_FALSE(interfaces.empty());
}
