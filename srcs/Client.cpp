#include "Client.hpp"
#include "Channel.hpp"

Client::Client(int fd, const std::string& ip, int port) 
	: _fd(fd), 
	  _ip(ip), 
	  _port(port), 
	  _isRegistered(false),
	  _hasGivenPassword(false) {}

Client::~Client() {}

void Client::addToInputBuffer(const std::string& data) {
	_inputBuffer += data;
}

bool Client::getNextCommand(std::string& commandOut) {
	size_t rnPos = _inputBuffer.find("\r\n");
	if (rnPos != std::string::npos) {
		commandOut = _inputBuffer.substr(0, rnPos);
		_inputBuffer.erase(0, rnPos + 2);
		return true; 
	}
	return false;
}

void Client::addToOutputBuffer(const std::string& message) {
	if (!message.empty() && (message.length() < 2 || message.substr(message.length() - 2) != "\r\n")) {
		_outputBuffer += (message + "\r\n");
	} else {
		_outputBuffer += message;
	}
}

const std::string& Client::getOutputBuffer() const {
	return _outputBuffer;
}

void Client::removeFromOutputBuffer(int bytesSent) {
	if (bytesSent > 0) {
		_outputBuffer.erase(0, bytesSent);
	}
}

// Getters & setters
int Client::getFd() const {
	return _fd;
}

const std::string& Client::getIp() const {
	return _ip;
}

int Client::getPort() const {
	return _port;
}

bool Client::hasGivenPassword() const {
	return _hasGivenPassword;
}

void Client::setHasGivenPassword(bool status) {
	_hasGivenPassword = status;
}

bool Client::isRegistered() const {
	return _isRegistered;
}

void Client::setRegistered(bool status) {
	_isRegistered = status;
}


const std::string& Client::getNickname() const {
	return _nickname;
}

void Client::setNickname(const std::string& nick) {
	_nickname = nick;
}


const std::string& Client::getUsername() const {
	return _username;
}

void Client::setUsername(const std::string& user) {
	_username = user;
}


const std::string& Client::getRealname() const {
	return _realname;
}

void Client::setRealname(const std::string& real) {
	_realname = real;
}

std::string Client::getHostmask() const {
	return _nickname + "!" + _username + "@" + _ip;
}
