#ifndef W_ADAPTER_MQTT_H
#define W_ADAPTER_MQTT_H

#include "WArguments.h"
#include <utility>
#include <new>
#include <Arduino.h>
#include "WCounterGuard.h"
#ifdef ESP8266
#include <coredecls.h>
#endif
#include "IPAddress.h"
#include "Client.h"
#include "Stream.h"

#define MQTT_VERSION_3_1      3
#define MQTT_VERSION_3_1_1    4

// MQTT_VERSION : Pick the version
//#define MQTT_VERSION MQTT_VERSION_3_1
#ifndef MQTT_VERSION
#define MQTT_VERSION MQTT_VERSION_3_1_1
#endif

// MQTT_KEEPALIVE : keepAlive interval in Seconds
#ifndef MQTT_KEEPALIVE
#define MQTT_KEEPALIVE 15
#endif

static_assert(MQTT_KEEPALIVE >= 0 && MQTT_KEEPALIVE <= UINT16_MAX, "MQTT keepalive must fit its 16-bit wire field");

// MQTT_SOCKET_TIMEOUT: socket timeout interval in Seconds
#ifndef MQTT_SOCKET_TIMEOUT
#define MQTT_SOCKET_TIMEOUT 2
#endif

static_assert(MQTT_SOCKET_TIMEOUT > 0 && MQTT_SOCKET_TIMEOUT <= UINT32_MAX / 1000U,
              "MQTT socket timeout must fit in a positive 32-bit millisecond interval");

// MQTT_MAX_TRANSFER_SIZE : limit how much data is passed to the network client
//  in each write call. Needed for the Arduino Wifi Shield. Leave undefined to
//  pass the entire MQTT packet in each write call.
//#define MQTT_MAX_TRANSFER_SIZE 80

// Possible values for client.state()
#define MQTT_CONNECTION_TIMEOUT     (-4)
#define MQTT_CONNECTION_LOST        (-3)
#define MQTT_CONNECT_FAILED         (-2)
#define MQTT_DISCONNECTED           (-1)
#define MQTT_CONNECTED               0
#define MQTT_CONNECT_BAD_PROTOCOL    1
#define MQTT_CONNECT_BAD_CLIENT_ID   2
#define MQTT_CONNECT_UNAVAILABLE     3
#define MQTT_CONNECT_BAD_CREDENTIALS 4
#define MQTT_CONNECT_UNAUTHORIZED    5

#define MQTTCONNECT     0x10U  // Client request to connect to Server
#define MQTTCONNACK     0x20U  // Connect Acknowledgment
#define MQTTPUBLISH     0x30U  // Publish message
#define MQTTPUBACK      0x40U  // Publish Acknowledgment
#define MQTTPUBREC      0x50U  // Publish Received (assured delivery part 1)
#define MQTTPUBREL      0x60U  // Publish Release (assured delivery part 2)
#define MQTTPUBCOMP     0x70U  // Publish Complete (assured delivery part 3)
#define MQTTSUBSCRIBE   0x80U  // Client Subscribe request
#define MQTTSUBACK      0x90U  // Subscribe Acknowledgment
#define MQTTUNSUBSCRIBE 0xA0U // Client Unsubscribe request
#define MQTTUNSUBACK    0xB0U // Unsubscribe Acknowledgment
#define MQTTPINGREQ     0xC0U // PING Request
#define MQTTPINGRESP    0xD0U // PING Response
#define MQTTDISCONNECT  0xE0U // Client is Disconnecting
#define MQTTReserved    0xF0U // Reserved

#define MQTTQOS0        0x00U
#define MQTTQOS1        0x02U
#define MQTTQOS2        0x04U

// Maximum size of fixed header and variable length size header
#define MQTT_MAX_HEADER_SIZE 5

#if defined(ESP8266) || defined(ESP32)
#include <functional>
#define MQTT_CALLBACK_SIGNATURE std::function<void(char*, char*, unsigned int, bool)> callback
#else
#define MQTT_CALLBACK_SIGNATURE void (*callback)(char*, char*, unsigned int, bool)
#endif

#define CHECK_STRING_LENGTH(l,s) do { if ((l) + 2 + strlen((s)) > getMaxPacketSize()) {_client->stop();return false;} } while (false)

class WAdapterMqtt: public Print {
public:
	WAdapterMqtt(const WAdapterMqtt&) = delete;
	WAdapterMqtt& operator=(const WAdapterMqtt&) = delete;
	WAdapterMqtt(bool debug, Client &client, int maxPacketSize) {
		this->debug = debug;
		this->_state = MQTT_DISCONNECTED;
		this->domain = "";
		setClient(client);
		this->stream = NULL;
		this->maxPacketSize = maxPacketSize > 0 ? static_cast<unsigned>(maxPacketSize) : 0U;
        lastOutActivity = lastInActivity = 0;
        pingOutstanding = false;
	}

	~WAdapterMqtt() {
		if (this->buffer) {
			// True if tones_freq is not a null pointer
			delete[] this->buffer;
		}
	}

	WAdapterMqtt& setServer(uint8_t *ip, uint16_t port) {
		IPAddress addr(ip[0], ip[1], ip[2], ip[3]);
		return setServer(addr, port);
	}

	WAdapterMqtt& setServer(const IPAddress& ip, uint16_t port) {
		this->ip = ip;
		this->port = port;
		this->domain = "";
		return *this;
	}

	WAdapterMqtt& setServer(const String& domain, uint16_t port) {

		this->domain = domain;
		this->port = port;
		return *this;
	}

    // Generic Arduino clients do not all implement availableForWrite().
    // Opt in only with a transport that reports a usable send window.
    void setIdleCallback(std::function<void()> callback, int (*capacity)() = nullptr) {
        onIdle = std::move(callback);
        writeCapacity = capacity;
    }
    bool isPacketBusy() const { return readingPacket || writingPacket || !canUseSocket(); }

    void servicePendingStop() {
        if (stopPending && !writingPacket && canUseSocket()) {
            stopPending = false;
            _client->stop();
        }
    }

	WAdapterMqtt& setCallback(MQTT_CALLBACK_SIGNATURE) {
		this->callback = std::move(callback);
		return *this;
	}

	WAdapterMqtt& setClient(Client &client) {
		this->_client = &client;
		return *this;
	}

	WAdapterMqtt& setStream(Stream &stream) {
		this->stream = &stream;
		return *this;
	}

	bool connect(const char *id) {
		return connect(id, NULL, NULL, 0, 0, 0, 0, 1);
	}

	bool connect(const char *id, const char *user, const char *pass) {
		return connect(id, user, pass, 0, 0, 0, 0, 1);
	}

	bool connect(const char *id, const char *user, const char *pass,
			const char *willTopic, uint8_t willQos, bool willRetain,
			const char *willMessage, bool cleanSession) {
        if (isPacketBusy()) return false;
        servicePendingStop();
		if (!connected()) {
            _state = MQTT_CONNECT_FAILED;
            if (maxPacketSize < MQTT_MAX_HEADER_SIZE + 12 || maxPacketSize > UINT16_MAX - MQTT_MAX_HEADER_SIZE ||
                !id || (willTopic && (!willMessage || willQos > 2))) {
                return false;
            }
            if (!buffer) {
                buffer = new (std::nothrow) uint8_t[maxPacketSize + 1];
                if (!buffer) return false;
            }
            const unsigned long started = millis();
			int result = 0;

			if (!domain.equals("")) {
				result = _client->connect(this->domain.c_str(), this->port);
			} else {
				result = _client->connect(this->ip, this->port);
			}
            if (onIdle && millis() != started) onIdle();
            if (stopPending || _state == MQTT_DISCONNECTED) {
                servicePendingStop();
                return false;
            }
			if (result == 1) {
				nextMsgId = 1;
                pendingSubackId = 0;
                subackStatus = 0;
				// Leave room in the buffer for header and variable length field
				uint16_t length = MQTT_MAX_HEADER_SIZE;
				unsigned int j;

#if MQTT_VERSION == MQTT_VERSION_3_1
	            uint8_t d[9] = {0x00,0x06,'M','Q','I','s','d','p', MQTT_VERSION};
	#define MQTT_HEADER_VERSION_LENGTH 9
	#elif MQTT_VERSION == MQTT_VERSION_3_1_1
				uint8_t d[7] = { 0x00, 0x04, 'M', 'Q', 'T', 'T', MQTT_VERSION };
#define MQTT_HEADER_VERSION_LENGTH 7
#endif
				for (j = 0; j < MQTT_HEADER_VERSION_LENGTH; j++) {
					buffer[length++] = d[j];
				}

				uint8_t v;
				if (willTopic) {
					v = static_cast<uint8_t>(0x04U | (static_cast<unsigned>(willQos) << 3U) | (willRetain ? 0x20U : 0U));
				} else {
					v = 0x00;
				}
				if (cleanSession) {
					v |= 0x02U;
				}

				if (user != NULL) {
					v |= 0x80U;

					if (pass != NULL) {
						v |= 0x40U;
					}
				}

				buffer[length++] = v;

				writeUint16(buffer + length, MQTT_KEEPALIVE);
				length += 2;

				CHECK_STRING_LENGTH(length, id);
				length = writeString(id, buffer, length);
				if (willTopic) {
					CHECK_STRING_LENGTH(length, willTopic);
					length = writeString(willTopic, buffer, length);
					CHECK_STRING_LENGTH(length, willMessage);
					length = writeString(willMessage, buffer, length);
				}

				if (user != NULL) {
					CHECK_STRING_LENGTH(length, user);
					length = writeString(user, buffer, length);
					if (pass != NULL) {
						CHECK_STRING_LENGTH(length, pass);
						length = writeString(pass, buffer, length);
					}
				}

				if (!write(MQTTCONNECT, buffer, length - MQTT_MAX_HEADER_SIZE)) {
                    _state = MQTT_CONNECT_FAILED;
                    _client->stop();
                    return false;
                }

                // Bound an individual socket wait with the raw clock. For
                // keepalive, both directions must use the same guarded clock.
                const unsigned long connackStarted = millis();

				while (!_client->available()) {
                    if (!_client->connected()) {
                        _state = MQTT_CONNECTION_LOST;
                        _client->stop();
                        return false;
                    }
                    yield();
                    if (onIdle) onIdle();
                    if (stopPending || _state == MQTT_DISCONNECTED) return false;
                    if (millis() - connackStarted >= MQTT_SOCKET_TIMEOUT * 1000UL) {
						_state = MQTT_CONNECTION_TIMEOUT;
						_client->stop();
						return false;
					}
				}
				uint8_t llen;
				uint16_t len = readPacket(&llen);

				if (len == 4 && buffer[0] == MQTTCONNACK && buffer[1] == 2 &&
                    (buffer[2] == 0 || (buffer[2] == 1 && !cleanSession && buffer[3] == 0)) &&
                    buffer[3] <= MQTT_CONNECT_UNAUTHORIZED) {
					if (buffer[3] == 0) {
						lastInActivity = wMillis();
						pingOutstanding = false;
						_state = MQTT_CONNECTED;
						return true;
					} else {
						_state = buffer[3];
					}
				} else if (len || _client->connected()) {
                    _state = MQTT_CONNECT_BAD_PROTOCOL;
                }
				_client->stop();
			} else {
				_state = MQTT_CONNECT_FAILED;
			}
			return false;
		}
		return true;
	}

	void disconnect() {
        if (isPacketBusy()) { abort(); return; }
        if (connected()) {
            const uint8_t packet[] = {MQTTDISCONNECT, 0};
            if (!writePacketBytes(packet, sizeof(packet))) return;
        }
		_state = MQTT_DISCONNECTED;
		_client->flush();
		_client->stop();
		lastInActivity = lastOutActivity = wMillis();
	}

	bool publish(const char* topic, const char* payload) {
		return publish(topic, payload, false);
	}

	bool publish(const char* topic, const char* payload, bool retained) {
		return payload && publish(topic, payload, strlen(payload), retained);
	}

	bool publish(const char* topic, const char* payload, unsigned int plength, bool retained) {
        return publish(WMqttTopic(topic), payload, plength, retained);
    }

    bool publish(WMqttTopic topic, const char* payload, unsigned int plength, bool retained) {
        if (isPacketBusy() || !topic.value || !*topic.value || (!payload && plength)) return false;
		if (connected()) {
			const size_t topicLength = strlen(topic.value);
			const size_t capacity = getMaxPacketSize();
			if (capacity < MQTT_MAX_HEADER_SIZE + 2 || topicLength > capacity - MQTT_MAX_HEADER_SIZE - 2 ||
				plength > capacity - MQTT_MAX_HEADER_SIZE - 2 - topicLength) {
				// Too long
				return false;
			}
			// Leave room in the buffer for header and variable length field
			uint16_t length = MQTT_MAX_HEADER_SIZE;
			length = writeString(topic.value, buffer, length);
			for (unsigned int i = 0; i < plength; i++) {
				buffer[length++] = payload[i];
			}
			uint8_t header = MQTTPUBLISH;
			if (retained) {
				header |= 1U;
			}
			return write(header, buffer, length - MQTT_MAX_HEADER_SIZE);
		}
		return false;
	}


	bool beginPublish(const char *topic, unsigned int plength, bool retained) {
        if (isPacketBusy()) return false;
		if (connected()) {
			if (!topic || !*topic) return false;
			const size_t topicLength = strlen(topic);
			const size_t capacity = getMaxPacketSize();
			if (capacity < MQTT_MAX_HEADER_SIZE + 2 ||
				topicLength > capacity - MQTT_MAX_HEADER_SIZE - 2 ||
				topicLength > UINT16_MAX - MQTT_MAX_HEADER_SIZE - 2 ||
				plength > UINT16_MAX - 2 - topicLength) return false;
			// Send the header and variable length field
			uint16_t length = MQTT_MAX_HEADER_SIZE;
			length = writeString(topic, buffer, length);
			uint8_t header = MQTTPUBLISH;
			if (retained) {
				header |= 1U;
			}
			size_t hlen = buildHeader(header, buffer,
					static_cast<uint16_t>(plength + length - MQTT_MAX_HEADER_SIZE));
            return writePacketBytes(buffer + MQTT_MAX_HEADER_SIZE - hlen,
                                    length - MQTT_MAX_HEADER_SIZE + hlen);
		}
		return false;
	}

	int endPublish() {
		return 1;
	}

	size_t write(uint8_t data) override {
		return write(&data, 1);
	}

	size_t write(const uint8_t *buffer, size_t size) override {
		if (isPacketBusy() || !connected()) return 0;
        return writePacketBytes(buffer, size) ? size : 0;
	}

	bool subscribe(const char *topic) {
		return subscribe(topic, 0);
	}

	bool subscribe(const char *topic, uint8_t qos) {
		if (isPacketBusy() || !topic || !*topic || qos > 1) {
			return false;
		}
		if (this->getMaxPacketSize() < MQTT_MAX_HEADER_SIZE + 5 + strlen(topic)) {
			// Too long
			return false;
		}
		if (connected()) {
			// Leave room in the buffer for header and variable length field
			uint16_t length = MQTT_MAX_HEADER_SIZE;
			nextMsgId++;
			if (nextMsgId == 0) {
				nextMsgId = 1;
			}
			writeUint16(buffer + length, nextMsgId);
			length += 2;
			length = writeString((char*) topic, buffer, length);
			buffer[length++] = qos;
			return write(MQTTSUBSCRIBE | MQTTQOS1, buffer,
					length - MQTT_MAX_HEADER_SIZE);
		}
		return false;
	}

    bool subscribeConfirmed(const char* topic) {
        if (!subscribe(topic)) return false;
        pendingSubackId = nextMsgId;
        subackStatus = 0;
        const unsigned long started = millis();
        while (connected() && millis() - started < MQTT_SOCKET_TIMEOUT * 1000UL) {
            if (!loop()) break;
            if (subackStatus != 0) return subackStatus > 0;
            yield();
            if (onIdle) onIdle();
        }
        return false;
    }

    void abort() {
        _state = MQTT_DISCONNECTED;
        pendingSubackId = 0;
        stopPending = true;
        servicePendingStop();
    }

	bool unsubscribe(const char *topic) {
		if (isPacketBusy() || !topic || !*topic || this->getMaxPacketSize() < 9 + strlen(topic)) {
			// Too long
			return false;
		}
		if (connected()) {
			uint16_t length = MQTT_MAX_HEADER_SIZE;
			nextMsgId++;
			if (nextMsgId == 0) {
				nextMsgId = 1;
			}
			writeUint16(buffer + length, nextMsgId);
			length += 2;
			length = writeString(topic, buffer, length);
			return write(MQTTUNSUBSCRIBE | MQTTQOS1, buffer,
					length - MQTT_MAX_HEADER_SIZE);
		}
		return false;
	}

	bool loop() {
        if (isPacketBusy()) return false;
        servicePendingStop();
		if (connected()) {
			unsigned long t = wMillis();
			if (MQTT_KEEPALIVE != 0 && (t - lastInActivity >= MQTT_KEEPALIVE * 1000UL
                    || t - lastOutActivity >= MQTT_KEEPALIVE * 1000UL)) {
				if (pingOutstanding) {
					this->_state = MQTT_CONNECTION_TIMEOUT;
					_client->stop();
					return false;
				} else {
					buffer[0] = MQTTPINGREQ;
					buffer[1] = 0;
					if (!writePacketBytes(buffer, 2)) return false;
					lastInActivity = t;
					pingOutstanding = true;
				}
			}
			if (_client->available()) {
				uint8_t llen;
				readingPacket = true;
				uint16_t len = readPacket(&llen);
                readingPacket = false;
				if (len > 0) {
					uint8_t type = buffer[0] & 0xF0U;
                    // While waiting for PINGRESP this timestamp owns the ping deadline.
                    if (!pingOutstanding || type == MQTTPINGRESP) lastInActivity = t;
					if (type == MQTTPUBLISH) {
                        // readPacket has validated the topic and packet identifier fit in the body.
                        const uint16_t topicLength = readUint16(buffer + llen + 1);
                        const unsigned qos = (buffer[0] & 0x06U) >> 1U;
                        const unsigned topicEnd = llen + 3U + topicLength;
                        const unsigned payloadStart = topicEnd + (qos == 1 ? 2U : 0U);
                        const uint16_t msgId = qos == 1 ? readUint16(buffer + topicEnd) : 0;
                        if (qos == 1 && !msgId) { abort(); return false; }
                        if (callback) {
                            char* topic = reinterpret_cast<char*>(buffer + llen + 2);
                            memmove(topic, topic + 1, topicLength);
                            topic[topicLength] = 0;
                            buffer[len] = 0;
                            callback(topic, reinterpret_cast<char*>(buffer + payloadStart),
                                     len - payloadStart, (buffer[0] & 1U) != 0);
                        }
                        if (qos == 1) {
                            buffer[0] = MQTTPUBACK;
                            buffer[1] = 2;
                            writeUint16(buffer + 2, msgId);
                            if (!writePacketBytes(buffer, 4)) return false;
                        }
                    } else if (type == MQTTSUBACK && pendingSubackId) {
                        if (len != llen + 4) {
                            abort();
                            return false;
                        }
                        if (readUint16(buffer + llen + 1) == pendingSubackId) {
                            subackStatus = buffer[llen + 3] == 0 ? 1 : -1;
                            pendingSubackId = 0;
                        }
					} else if (type == MQTTPINGREQ) {
						buffer[0] = MQTTPINGRESP;
						buffer[1] = 0;
						if (!writePacketBytes(buffer, 2)) return false;
					} else if (type == MQTTPINGRESP) {
						pingOutstanding = false;
					}
				} else if (!connected()) {
					// readPacket has closed the connection
					return false;
				}
			}
			return true;
		}
		return false;
	}

	bool connected() {
		bool rc;
		if (_client == NULL) {
			rc = false;
		} else {
			rc = (int) _client->connected();
			if (!rc) {
				if (this->_state == MQTT_CONNECTED && !isPacketBusy()) {
					this->_state = MQTT_CONNECTION_LOST;
					_client->flush();
					_client->stop();
				}
			}
		}
        return rc && _state == MQTT_CONNECTED;
	}

	int state() {
		return this->_state;
	}

	unsigned int getMaxPacketSize() {
		return this->maxPacketSize;
	}

private:
    std::function<void()> onIdle;
    int (*writeCapacity)() = nullptr;
    unsigned long packetStarted = 0;
    bool readingPacket = false;
    bool writingPacket = false;
    bool stopPending = false;
    static bool canUseSocket() {
#ifdef ESP8266
        // Synchronous TCP can wait for acknowledgements only on the sketch continuation.
        return can_yield();
#else
        return true;
#endif
    }
    uint16_t pendingSubackId = 0;
    int8_t subackStatus = 0;
	bool debug;
	Client *_client;
	unsigned int maxPacketSize;
	uint8_t *buffer = nullptr;
	uint16_t nextMsgId = 0;
	unsigned long lastOutActivity;
	unsigned long lastInActivity;
	bool pingOutstanding;
	MQTT_CALLBACK_SIGNATURE = nullptr;
	IPAddress ip;
	String domain;
	uint16_t port = 1883;
	Stream *stream;
	int _state;

	uint16_t readPacket(uint8_t *lengthLength) {
		uint16_t len = 0;
		packetStarted = millis();
		if (!readByte(buffer, &len))
			return 0;
		bool isPublish = (buffer[0] & 0xF0U) == MQTTPUBLISH;
		uint32_t multiplier = 1;
		uint16_t length = 0;
		uint8_t digit = 0;
		unsigned payloadOffset = 0;
		uint8_t start = 0;

		do {
			if (len == 5) {
				// Invalid remaining length encoding - kill the connection
				_state = MQTT_DISCONNECTED;
				_client->stop();
				return 0;
			}
			if (!readByte(&digit))
				return 0;
			buffer[len++] = digit;
            const uint32_t nextLength = static_cast<uint32_t>(length) + (digit & 127U) * multiplier;
            if (nextLength > maxPacketSize) {
                _client->stop(); _state = MQTT_DISCONNECTED; return 0;
            }
            length = static_cast<uint16_t>(nextLength);
			multiplier *= 128;
		} while ((digit & 128U) != 0);
		*lengthLength = static_cast<uint8_t>(len - 1);
        // A non-minimal length can disguise malformed acknowledgements.
        if (length > maxPacketSize - len || (len > 2 && digit == 0)) {
            abort();
            return 0;
        }
        if (_state == MQTT_CONNECTED && !isPublish) {
            const uint8_t type = buffer[0] & 0xF0U;
            if (buffer[0] != type || ((type == MQTTPINGRESP || type == MQTTPINGREQ) && length)) {
                abort();
                return 0;
            }
        }

		if (isPublish) {
            if (length < 2) { _client->stop(); return 0; }
			// Read in topic length to calculate bytes to skip over for Stream writing
			if (!readByte(buffer, &len))
				return 0;
			if (!readByte(buffer, &len))
				return 0;
			const unsigned topicLength = readUint16(buffer + *lengthLength + 1);
            const unsigned qos = (buffer[0] & 0x06U) >> 1U;
            payloadOffset = 2U + topicLength + (qos == 1 ? 2U : 0U);
            if (qos > 1 || (!qos && (buffer[0] & 8U)) || !topicLength || payloadOffset > length) {
                abort();
                return 0;
            }
            start = 2;
		}

		for (uint16_t i = start; i < length; i++) {
			if (!readByte(&digit))
				return 0;
			buffer[len++] = digit;
		}
        if (isPublish) {
            const uint8_t* topic = buffer + *lengthLength + 3;
            const unsigned size = readUint16(topic - 2);
            // Validate the entire packet before delivering even one byte to
            // the stream. A NUL would otherwise truncate the callback topic.
            if (memchr(topic, 0, size) || memchr(topic, '+', size) || memchr(topic, '#', size) ||
                (payloadOffset > size + 2 && !readUint16(topic + size))) {
                abort();
                return 0;
            }
            if (stream) stream->write(buffer + len - length + payloadOffset, length - payloadOffset);
        }

		return len;
	}

	// reads a byte into result
	bool readByte(uint8_t *result) {
		while (!_client->available()) {
            if (!_client->connected()) {
                _state = MQTT_CONNECTION_LOST;
                _client->stop();
                return false;
            }
			yield();
            if (onIdle) { onIdle(); }
            // OTA or Wi-Fi loss may have aborted the session while yielding.
            // The socket may still have readable data until the loop closes it.
            if (stopPending || _state == MQTT_DISCONNECTED) return false;
            // One deadline for the whole packet, independent of fragmentation.
            if (millis() - packetStarted >= MQTT_SOCKET_TIMEOUT * 1000UL) {
                _client->stop();
                _state = MQTT_CONNECTION_TIMEOUT;
				return false;
			}
		}
		const int value = _client->read();
        if (value < 0) {
            _client->stop();
            _state = MQTT_CONNECTION_LOST;
            return false;
        }
		*result = static_cast<uint8_t>(value);
		return true;
	}

	// reads a byte into result[*index] and increments index
	bool readByte(uint8_t *result, uint16_t *index) {
		uint16_t current_index = *index;
		uint8_t *write_address = &(result[current_index]);
		if (readByte(write_address)) {
			*index = current_index + 1;
			return true;
		}
		return false;
	}

    // A later packet cannot complete an earlier, partially written MQTT frame.
    bool writePacketBytes(const uint8_t* data, size_t length) {
        writingPacket = true;
        const unsigned long started = millis();
        while (length && !stopPending && millis() - started < MQTT_SOCKET_TIMEOUT * 1000UL) {
            size_t count = length;
            if (writeCapacity) {
                const int space = writeCapacity();
                if (space <= 0) {
                    if (!_client->connected()) break;
                    yield();
                    if (onIdle) onIdle();
                    continue;
                }
                if (static_cast<size_t>(space) < count) count = static_cast<size_t>(space);
            }
            if (_client->write(data, count) != count) break;
            data += count;
            length -= count;
            // Hold the packet guard across callbacks: a serial report may log
            // over MQTT and must not overwrite the buffer being transmitted.
            if (onIdle && (length || millis() - started >= 25)) onIdle();
        }
        writingPacket = false;
        if (length || stopPending) {
            abort();
            return false;
        }
        lastOutActivity = wMillis();
        return true;
    }

    bool write(uint8_t header, uint8_t *buf, uint16_t length) {
        const size_t headerLength = buildHeader(header, buf, length);
        const uint8_t* data = buf + MQTT_MAX_HEADER_SIZE - headerLength;
        size_t remaining = length + headerLength;
#ifdef MQTT_MAX_TRANSFER_SIZE
        static_assert(MQTT_MAX_TRANSFER_SIZE > 0, "MQTT transfer size must be positive");
        while (remaining > MQTT_MAX_TRANSFER_SIZE) {
            if (!writePacketBytes(data, MQTT_MAX_TRANSFER_SIZE)) return false;
            data += MQTT_MAX_TRANSFER_SIZE;
            remaining -= MQTT_MAX_TRANSFER_SIZE;
        }
#endif
        return writePacketBytes(data, remaining);
    }

    static uint16_t readUint16(const uint8_t* data) {
        return static_cast<uint16_t>((static_cast<unsigned>(data[0]) << 8U) | data[1]);
    }

    static void writeUint16(uint8_t* data, uint16_t value) {
        data[0] = static_cast<uint8_t>(static_cast<unsigned>(value) >> 8U);
        data[1] = static_cast<uint8_t>(value);
    }

	uint16_t writeString(const char *string, uint8_t *buf, uint16_t pos) {
        const size_t length = strlen(string);
        writeUint16(buf + pos, static_cast<uint16_t>(length));
        pos += 2;
        memmove(buf + pos, string, length); // NOLINT(bugprone-not-null-terminated-result): MQTT strings use a length prefix.
        return static_cast<uint16_t>(pos + length);
	}

	// Build up the header ready to send
	// Returns the size of the header
	// Note: the header is built at the end of the first MQTT_MAX_HEADER_SIZE bytes, so will start
	//       (MQTT_MAX_HEADER_SIZE - <returned size>) bytes into the buffer
	size_t buildHeader(uint8_t header, uint8_t *buf, uint16_t length) {
		uint8_t lenBuf[4];
		uint8_t llen = 0;
		uint8_t digit;
		uint8_t pos = 0;
		uint16_t len = length;
		do {
			digit = len % 128;
			len = len / 128;
			if (len > 0) {
				digit |= 0x80U;
			}
			lenBuf[pos++] = digit;
			llen++;
		} while (len > 0);

		buf[4 - llen] = header;
		for (int i = 0; i < llen; i++) {
			buf[MQTT_MAX_HEADER_SIZE - llen + i] = lenBuf[i];
		}
		return llen + 1; // Full header size is variable length bit plus the 1-byte fixed header
	}

};

#endif
