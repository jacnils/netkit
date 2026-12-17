/** netkit
 *  C++23 cross-platform networking toolkit library providing safe Unix-style sockets and protocol abstractions.
 *
 *  Copyright (c) 2025-2026 Jacob Nilsson
 *  Licensed under the MIT License.
 *
 *  @file request_handler.hpp
 *  @license MIT
 *  @note Part of the Netkit library.
 *  @brief Provides a handler for HTTP server requests.
 */
#pragma once

#ifdef NETKIT_HTTP

#include <algorithm>
#include <fstream>
#include <ranges>
#include <sstream>

#include <netkit/tcp/tcp_stream.hpp>
#include <netkit/body/buffer_body.hpp>
#include <netkit/http/basic_request_handler.hpp>
#include <netkit/http/predefined.hpp>
#include <netkit/network/utility.hpp>
#include <netkit/utility.hpp>
#include <netkit/except.hpp>
#include <netkit/body/async_stream_body.hpp>
#include <netkit/body/async_chunked_body.hpp>
#include <netkit/body/chunked_body.hpp>
#include <netkit/http/header.hpp>
#include <netkit/stream/utility.hpp>

namespace netkit::http::server {
    namespace detail {
        template <typename HeaderRange>
        std::string serialize_response_headers(const HeaderRange& headers) {
            std::ostringstream output;
            for (const auto& header : headers) {
                if (netkit::http::header_name{header.name} == "content-length")
                    continue;
                output << header.name << ": " << header.data << "\r\n";
            }
            return output.str();
        }
    }

    template <typename S = server_settings>
    class request_handler : public basic_request_handler<> {
	    static std::vector<cookie> get_cookies_from_request(const std::string& cookie_header) {
	    	std::vector<cookie> cookies;
	    	std::string cookie_str = cookie_header + ";";

	    	while (cookie_str.find(';') != std::string::npos) {
	    		std::string cookie = cookie_str.substr(0, cookie_str.find(';'));
	    		cookie_str = cookie_str.substr(cookie_str.find(';') + 1);

	    		std::string name = cookie.substr(0, cookie.find('='));
	    		std::string value = cookie.substr(cookie.find('=') + 1);

	    		if (!name.empty() && !value.empty()) {
	    			if (name.front() == ' ') {
	    				name = name.substr(1);
	    			}
	    			cookies.push_back({name, value});
	    		}
	    	}

	    	return cookies;
	    }

    	static std::unordered_map<std::string, std::string> default_read_from_session_file(const std::string& f) {
	    	std::unordered_map<std::string, std::string> session;

	    	std::ifstream file(f);

	    	if (!file.good()) {
	    		file.close();
	    		return {};
	    	}

	    	if (!file.is_open()) {
	    		throw netkit::io_error("failed to open session file (read_from_session_file()): " + f);
	    	}

	    	std::string line{};
	    	while (std::getline(file, line)) {
	    		if (line.find('=') != std::string::npos) {
	    			std::string key = line.substr(0, line.find('='));
	    			std::string value = line.substr(line.find('=') + 1);

	    			session[key] = value;
	    		}
	    	}

	    	file.close();

	    	return session;
	    }

    	static void default_write_to_session_file(const std::string& f, const std::unordered_map<std::string, std::string>& session) {
	    	auto directory = std::filesystem::path(f).parent_path();
	    	if (!std::filesystem::exists(directory)) {
	    		std::filesystem::create_directories(directory);
	    	}
	    	std::ofstream file(f, std::ios::trunc);

	    	if (!file.is_open() || !file.good()) {
	    		throw netkit::io_error("failed to open session file (write_to_session_file()): " + f);
	    	}

	    	for (const auto& it : session) {
	    		file << it.first << "=" << it.second << "\n";
	    	}

	    	file.close();
	    }

        [[nodiscard]] static std::unordered_map<std::string, std::string>
        get_headers(const std::string& header_part) {
	        std::unordered_map<std::string, std::string> headers_map;
            for (const auto& header : netkit::http::parse_headers(header_part))
                headers_map[header.name.value()] = header.value;

	        return headers_map;
	    }

        struct status_line {
	    	std::string method{"GET"};
	    	std::string path{"/"};
	    	std::string http_version{"HTTP/1.1"};
	    };

        struct parsed_request_headers {
            std::unordered_map<std::string, std::string> headers;
            status_line request_line;
            bool is_chunked{false};
            std::size_t content_length{0};
        };

        static status_line get_status_line(const std::string& header_part) {
    		status_line line{};
    		std::istringstream hs(header_part);
    		std::string first_line{};
    		if (std::getline(hs, first_line)) {
    			if (first_line.back() == '\r') first_line.pop_back();
    			std::istringstream line_ss(first_line);
    			line_ss >> line.method >> line.path >> line.http_version;
    		}
    		return line;
    	}

        static parsed_request_headers parse_request_headers(const std::string& header_part) {
            parsed_request_headers parsed;
            parsed.headers = get_headers(header_part);
            parsed.request_line = get_status_line(header_part);

            if (const auto encoding = parsed.headers.find("transfer-encoding");
                encoding != parsed.headers.end())
                parsed.is_chunked = encoding->second.find("chunked") != std::string::npos;

            if (const auto length = parsed.headers.find("content-length");
                length != parsed.headers.end()) {
                try {
                    parsed.content_length = std::stoull(length->second);
                }
                catch (...) {
                    throw parsing_error("invalid Content-Length");
                }
            }

            return parsed;
        }

        template <typename Request>
        bool prepare_request(
            Request& req,
            const status_line& request_line,
            const std::unordered_map<std::string, std::string>& header_map,
            std::string ip_address,
            server_settings& settings,
            std::string& session_id,
            bool& session_id_found,
            bool& erase_associated) const
        {
            req.ip_address = std::move(ip_address);
            if (!netkit::network::is_ipv4(req.ip_address) && !netkit::network::is_ipv6(req.ip_address))
                throw parsing_error("invalid IP address: " + req.ip_address);

            if (std::ranges::find(settings.blacklisted_ips, req.ip_address) != settings.blacklisted_ips.end())
                return false;

            req.version = request_line.http_version == "HTTP/1.0" ? 10 : 11;

            const auto& full_path = request_line.path;
            if (full_path.empty() || full_path[0] != '/')
                throw parsing_error("invalid path: " + full_path);

            const auto query_pos = full_path.find('?');
            if (query_pos != std::string::npos) {
                req.endpoint = full_path.substr(0, query_pos);
                req.query = netkit::utility::parse_fields(full_path.substr(query_pos + 1));
            } else {
                req.endpoint = full_path;
            }

            for (const auto& [name, value] : header_map) {
                if (name == "content-type")
                    req.content_type = value;
                else if (name == "user-agent")
                    req.user_agent = value;
                else if (name == "cookie")
                    req.cookies = get_cookies_from_request(value);
            }

            for (const auto& request_cookie : req.cookies) {
                if (request_cookie.name == settings.session_cookie_name
                    && !request_cookie.value.empty() && settings.enable_session) {
                    session_id = request_cookie.value;
                    session_id_found = true;
                    break;
                }
            }

            if (session_id_found) {
                std::erase(session_id, '/');
                const std::filesystem::path session_file =
                    settings.session_directory + "/session_" + session_id + ".txt";
                req.session = settings.read_from_session_file(session_file.string());
                req.session_id = session_id;

                if (!std::filesystem::exists(session_file)) {
                    erase_associated = true;
                    for (const auto& associated_cookie : settings.associated_session_cookies) {
                        std::erase_if(req.cookies, [&associated_cookie](const cookie& cookie) {
                            return cookie.name == associated_cookie;
                        });
                    }
                    std::erase_if(req.cookies, [&settings](const cookie& cookie) {
                        return cookie.name == settings.session_cookie_name;
                    });
                    req.session.clear();
                    req.session_id.clear();
                } else {
                    req.session = settings.read_from_session_file(session_file.string());
                    req.session_id = session_id;
                }
            }

            return true;
        }

        template <typename Response>
        std::string build_response_headers(
            Response& response,
            server_settings& settings,
            std::string& session_id,
            bool session_id_found,
            bool erase_associated,
            bool close) const
        {
            std::stringstream header_section;
            header_section << "HTTP/1.1 " << response.http_status << " "
                << netkit::http::get_message(response.http_status).value_or("Unknown") << "\r\n";

            if (!response.content_type.empty())
                header_section << "Content-Type: " << response.content_type << "\r\n";
            if (!response.allow_origin.empty())
                header_section << "Access-Control-Allow-Origin: " << response.allow_origin << "\r\n";
            if (!response.location.empty())
                header_section << "Location: " << response.location << "\r\n";

            if (response.redirection == redirect_type::temporary)
                header_section << "Cache-Control: no-cache\r\n";
            else if (response.redirection == redirect_type::permanent)
                header_section << "Cache-Control: no-store\r\n";

            if (!session_id_found && settings.enable_session) {
                session_id = netkit::utility::generate_random_string();
                response.cookies.push_back({
                    .name = settings.session_cookie_name,
                    .value = session_id,
                    .expires = 0,
                    .path = "/",
                    .same_site = "Strict",
                    .http_only = true,
                    .secure = settings.session_is_secure
                });
            } else if (settings.enable_session) {
                const std::string session_file = settings.session_directory + "/session_" + session_id + ".txt";
                auto stored = settings.read_from_session_file(session_file);
                for (const auto& [key, value] : response.session)
                    stored[key] = value;
                settings.write_to_session_file(session_file, stored);
            }

            for (const auto& response_cookie : response.cookies) {
                std::string cookie_str = response_cookie.name + "=" + response_cookie.value + "; ";
                if (response_cookie.expires != 0)
                    cookie_str += "Expires="
                        + netkit::utility::convert_unix_millis_to_gmt(response_cookie.expires) + "; ";
                else
                    cookie_str += "Expires=session; ";
                if (response_cookie.http_only)
                    cookie_str += "HttpOnly; ";
                if (response_cookie.secure)
                    cookie_str += "Secure; ";
                if (!response_cookie.path.empty())
                    cookie_str += "Path=" + response_cookie.path + "; ";
                if (!response_cookie.domain.empty())
                    cookie_str += "Domain=" + response_cookie.domain + "; ";
                if (!response_cookie.same_site.empty()
                    && (response_cookie.same_site == "Strict"
                        || response_cookie.same_site == "Lax"
                        || response_cookie.same_site == "None"))
                    cookie_str += "SameSite=" + response_cookie.same_site + "; ";
                for (const auto& attribute : response_cookie.attributes)
                    cookie_str += attribute + "; ";
                for (const auto& [name, value] : response_cookie.extra_attributes)
                    cookie_str += name + "=" + value + "; ";
                header_section << "Set-Cookie: " << cookie_str << "\r\n";
            }

            if (erase_associated) {
                for (const auto& cookie : settings.associated_session_cookies)
                    response.delete_cookies.push_back(cookie);
            }

            for (const auto& cookie : response.delete_cookies)
                header_section << "Set-Cookie: " << cookie
                    << "=; Expires=Thu, 01 Jan 1970 00:00:00 GMT; \r\n";

            header_section << detail::serialize_response_headers(response.headers);

            if (close)
                header_section << "Connection: close\r\n";

            header_section << "Content-Length: " << response.body->size().value_or(0) << "\r\n\r\n";
            return header_section.str();
        }

        static bool is_body_method(const std::string& method) {
            return method == "POST" || method == "PUT" || method == "PATCH" || method == "DELETE";
        }

        static void ensure_session_callbacks(server_settings& settings) {
            if (settings.read_from_session_file == nullptr)
                settings.read_from_session_file = default_read_from_session_file;
            if (settings.write_to_session_file == nullptr)
                settings.write_to_session_file = default_write_to_session_file;
        }

        static void write_response_body(tcp::tcp_stream& client_sock, response& response) {
            char buffer[4096];
            while (true) {
                auto result = response.body->read(buffer, sizeof(buffer));
                using status_t = netkit::body::read_status;

                switch (result.get_status()) {
                case status_t::error:
                    throw netkit::io_error("Body read error");
                case status_t::timeout:
                    continue;
                case status_t::ok:
                case status_t::eof: {
                    const auto bytes = result.get_bytes_read();
                    if (bytes > 0) {
                        std::size_t total_sent = 0;
                        while (total_sent < bytes) {
                            auto [sent, write_status] = client_sock.write_all(std::span<const std::byte>(
                                reinterpret_cast<const std::byte*>(buffer + total_sent), bytes - total_sent));
                            if (write_status == netkit::stream::stream_status::error)
                                throw netkit::socket_error("Socket write error");
                            total_sent += sent;
                        }
                    }
                    if (result.get_status() == status_t::eof)
                        return;
                    break;
                }
                default:
                    break;
                }
            }
        }

        static netkit::io::task<void> write_response_body(
            tcp::async_tcp_stream& client_sock,
            async_response& response)
        {
            char buffer[4096];
            while (true) {
                auto result = co_await response.body->read(buffer, sizeof(buffer));
                using status_t = netkit::body::read_status;

                switch (result.get_status()) {
                case status_t::error:
                    throw netkit::io_error("Body read error");
                case status_t::timeout:
                    continue;
                case status_t::ok:
                case status_t::eof: {
                    const auto bytes = result.get_bytes_read();
                    if (bytes > 0) {
                        std::size_t total_sent = 0;
                        while (total_sent < bytes) {
                            auto [sent, write_status] = co_await client_sock.write_all(std::span<const std::byte>(
                                reinterpret_cast<const std::byte*>(buffer + total_sent), bytes - total_sent));
                            if (write_status == netkit::stream::stream_status::error)
                                throw netkit::socket_error("Socket write error");
                            total_sent += sent;
                        }
                    }
                    if (result.get_status() == status_t::eof)
                        co_return;
                    break;
                }
                default:
                    break;
                }
            }
        }

    public:
        netkit::io::task<void>
        handle(std::unique_ptr<tcp::async_tcp_stream> client_sock, server_settings& settings, const async_request_callback& callback) const override {
            if (!client_sock) {
                co_return;
            }

            bool close = false;

			// fix for potential stack overflow when you're compiling with no compiler optimizations
			// only seems to happen on windows?
			// TODO: move to server_settings?
            constexpr std::size_t MAX_REQUESTS_PER_CONNECTION = 100;
            std::size_t requests_served = 0;

            while (!close) {
                if (++requests_served >= MAX_REQUESTS_PER_CONNECTION) {
                    close = true;
                }

                ensure_session_callbacks(settings);

                async_request req{};
                auto [headers, overflow] = co_await stream::read_until(*client_sock, "\r\n\r\n");
                if (headers.empty()) {
                    co_return;
                }

                auto parsed_headers = parse_request_headers(headers);
                const auto& header_map = parsed_headers.headers;
                req.method = parsed_headers.request_line.method;

                if (header_map.contains("connection")) {
                    if (header_map.at("connection").find("close") != std::string::npos)
                        close = true;
                }

                if (header_map.contains("expect")) {
                    if (header_map.at("expect").find("100-continue") != std::string::npos)
                        co_await client_sock->write_all("HTTP/1.1 100 Continue\r\n\r\n");
                    else {
                        std::string response = "HTTP/1.1 417 Expectation Failed\r\n"
                            "Content-Length: 0\r\n"
                            "Connection: close\r\n"
                            "\r\n";

                        co_await client_sock->write_all(response);
                        co_return;
                    }
                }

                req.headers = header_map;
                if (is_body_method(req.method)) {
                    if (parsed_headers.is_chunked) {
                        req.body = std::make_unique<netkit::body::async_chunked_body>(
                            *client_sock, std::move(overflow));
                    } else {
                        req.body = std::make_unique<netkit::body::async_stream_body>(
                            *client_sock, parsed_headers.content_length, std::move(overflow));
                    }
                }

                std::string session_id{};
                bool session_id_found = false;
                bool erase_associated = false;
                if (!prepare_request(
                        req,
                        parsed_headers.request_line,
                        header_map,
                        client_sock->peer().get_ip(),
                        settings,
                        session_id,
                        session_id_found,
                        erase_associated))
                    co_return;

                auto response = co_await callback(req);
                auto header_section = build_response_headers(
                    response, settings, session_id, session_id_found, erase_associated, close);

                if (response.stop) {
                    co_return;
                }

                co_await client_sock->write_all(header_section);
                co_await write_response_body(*client_sock, response);
                co_return;
            }

            client_sock->close();
        }

        void handle(std::unique_ptr<tcp::tcp_stream> client_sock, server_settings& settings, const request_callback& callback) const override {
            if (!client_sock) {
                return;
            }

            bool close = false;

            while (!close) {
                ensure_session_callbacks(settings);

                request req{};
                auto [headers, overflow] = netkit::stream::read_until(*client_sock, "\r\n\r\n");
                if (headers.empty()) {
                    return;
                }

                auto parsed_headers = parse_request_headers(headers);
                const auto& header_map = parsed_headers.headers;
                req.method = parsed_headers.request_line.method;

                if (header_map.contains("connection")) {
                    if (header_map.at("connection").find("close") != std::string::npos)
                        close = true;
                }

                if (header_map.contains("expect")) {
                    if (header_map.at("expect").find("100-continue") != std::string::npos)
                        client_sock->write_all("HTTP/1.1 100 Continue\r\n\r\n");
                    else {
                        std::string response = "HTTP/1.1 417 Expectation Failed\r\n"
                            "Content-Length: 0\r\n"
                            "Connection: close\r\n"
                            "\r\n";

                        client_sock->write_all(response);
                        close = true;
                        break;
                    }
                }

                req.headers = header_map;
                if (is_body_method(req.method)) {
                    if (parsed_headers.is_chunked) {
                        req.body = std::make_unique<netkit::body::chunked_body>(
                            *client_sock, std::move(overflow));
                    } else {
                        req.body = std::make_unique<netkit::body::stream_body>(
                            *client_sock, parsed_headers.content_length, std::move(overflow));
                    }
                }

                std::string session_id{};
                bool session_id_found = false;
                bool erase_associated = false;
                if (!prepare_request(
                        req,
                        parsed_headers.request_line,
                        header_map,
                        client_sock->peer().get_ip(),
                        settings,
                        session_id,
                        session_id_found,
                        erase_associated))
                    return;

                auto response = callback(req);
                auto header_section = build_response_headers(
                    response, settings, session_id, session_id_found, erase_associated, close);

                if (response.stop) {
                    return;
                }

                client_sock->write_all(header_section);
                write_response_body(*client_sock, response);
                return;
            }

            client_sock->close();
        }
    };
}

#endif
