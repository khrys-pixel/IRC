#include "IrcServer.hpp"

Channel::t_modeEntry	*Channel::getModeCmds()
{
	static Channel::t_modeEntry	cmds[] = {{'i', &Channel::modeI},
	{'t', &Channel::modeT}, {'k', &Channel::modeK}, {'o', &Channel::modeO},
	{'l', &Channel::modeL}, {0, NULL}};

	return (cmds);
}

// Which flags consume the next MODE argument: k and o always, l only when set
bool	Channel::modeNeedsArg(char sign, char c) {
	return (c == 'k' || c == 'o' || (c == 'l' && sign == '+'));
}

bool	Channel::modeI(IrcServer &server, Client *client, t_modeCmd cmd, const std::string &arg) {
	(void)server;
	(void)client;
	(void)arg;
	bool	status = (cmd.sign == '+');
	if (_inviteOnly == status)
		return false; // nothing changes, nothing to announce
	this->setInviteOnly(status);
	return true;
}

bool	Channel::modeT(IrcServer &server, Client *client, t_modeCmd cmd, const std::string &arg) {
	(void)server;
	(void)client;
	(void)arg;
	bool	status = (cmd.sign == '+');
	if (_topicRestriction == status)
		return false;
	this->setTopicRestriction(status);
	return true;
}

bool	Channel::modeK(IrcServer &server, Client *client, t_modeCmd cmd, const std::string &arg) {
	if (cmd.sign == '+') {
		if (!this->getKey().empty()) {
			server.sendToClientBuffer(client, ERR_KEYSET_CODE + client->getNickname() + " " + _name + ERR_KEYSET_MSG);
			return false;
		}
		this->setKey(arg);
	} else {
		if (this->getKey().empty())
			return false;
		if (arg != this->getKey()) {
			server.sendToClientBuffer(client, ERR_BADCHANNELKEY_CODE + client->getNickname() + " " + _name + ERR_BADCHANNELKEY_MSG);
			return false;
		}
		this->setKey("");
	}
	return true;
}

bool	Channel::modeO(IrcServer &server, Client *client, t_modeCmd cmd, const std::string &arg) {
	Client	*target = NULL;
	for (std::map<int, Client *>::iterator it = _members.begin(); it != _members.end(); it++) {
		if (it->second->getNickname() == arg)
			target = it->second;
	}
	if (!target) {
		server.sendToClientBuffer(client, ERR_USERNOTINCHANNEL_CODE + client->getNickname() + " " + arg
			+ " " + _name + ERR_USERNOTINCHANNEL_MSG);
		return false;
	}
	if (cmd.sign == '+') {
		if (isOperator(target))
			return false;
		this->addOperator(target);
	} else {
		if (!isOperator(target))
			return false;
		this->removeOperator(target->getFd());
	}
	return true;
}

bool	Channel::modeL(IrcServer &server, Client *client, t_modeCmd cmd, const std::string &arg) {
	if (cmd.sign == '+') {
		std::stringstream	ss;
		ss << arg;
		int	limit = 0;
		ss >> limit;
		if (ss.fail() || !ss.eof() || limit <= 0) {
			server.sendToClientBuffer(client, ERR_INVALIDMODEPARAM_CODE + client->getNickname() + " " + _name
				+ " l " + arg + ERR_INVALIDMODEPARAM_MSG);
			return false;
		}
		this->setUserLimit(limit);
	} else {
		if (_userLimit == -1)
			return false;
		this->setUserLimit(-1);
	}
	return true;
}
