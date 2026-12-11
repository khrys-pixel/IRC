#include "IrcServer.hpp"

void IrcServer::initCommands() {
	_commandMap["PASS"] = &IrcServer::handlePass;
	_commandMap["NICK"] = &IrcServer::handleNick;
	_commandMap["USER"] = &IrcServer::handleUser;
	_commandMap["PING"] = &IrcServer::handlePing;
	_commandMap["JOIN"] = &IrcServer::handleJoin;
	_commandMap["PRIVMSG"] = &IrcServer::handlePrivmsg;
	_commandMap["MODE"] = &IrcServer::handleMode;
	_commandMap["KICK"] = &IrcServer::handleKick;
	_commandMap["INVITE"] = &IrcServer::handleInvite;
	_commandMap["TOPIC"] = &IrcServer::handleTopic;
}

void IrcServer::checkAndRegister(Client* client) {
	std::string nick = client->getNickname();
	if (!client->isRegistered() && client->hasGivenPassword() && 
		!client->getNickname().empty() && !client->getUsername().empty()) {
		client->setRegistered(true);

		formatAndSend(client, NULL, NULL, RPL_WELCOME_MSG + nick, RPL_WELCOME_CODE);
		formatAndSend(client, NULL, NULL, RPL_YOURHOST_MSG, RPL_YOURHOST_CODE);
		formatAndSend(client, NULL, NULL, RPL_CREATED_MSG, RPL_CREATED_CODE);
		formatAndSend(client, NULL, NULL, RPL_MYINFO_MSG, RPL_MYINFO_CODE);
	}
}

void	IrcServer::handlePass(Client* client, const std::vector<std::string>& params) {
	if (client->isRegistered()) {
		formatAndSend(client, NULL, NULL, ERR_ALREADYREGISTERED_MSG, ERR_ALREADYREGISTERED_CODE);
		return;
	}
	if (params.empty()) {
		formatAndSend(client, NULL, NULL, " PASS" ERR_NEEDMOREPARAMS_MSG, ERR_NEEDMOREPARAMS_CODE);
		return;
	}
	if (params[0] == _password) {
		client->setHasGivenPassword(true);
	} else {
		formatAndSend(client, NULL, NULL, ERR_PASSWDMISMATCH_MSG, ERR_PASSWDMISMATCH_CODE);
		return ;
	}
}

void	IrcServer::handleNick(Client* client, const std::vector<std::string>& params) {
	if (params.empty()) {
		formatAndSend(client, NULL, NULL, ERR_NONICKNAMEGIVEN_MSG, ERR_NONICKNAMEGIVEN_CODE);
		return;
	}
	if (!checkNickFormat(params[0])) {
		formatAndSend(client, NULL, NULL, " " + params[0] + ERR_ERRONEUSNICKNAME_MSG, ERR_ERRONEUSNICKNAME_CODE);
		return ;
	}
	Client *existing = findClientByNick(params[0]);
	if (existing && existing != client) {
		formatAndSend(client, NULL, NULL, " " + params[0] + ERR_NICKINUSE_MSG, ERR_NICKINUSE_CODE);
		return ;
	}
	// Same nick, nothing to do
	if (existing == client && client->getNickname() == params[0])
		return ;

	if (!client->isRegistered()) {
		client->setNickname(params[0]);
		checkAndRegister(client);
		return ;
	}

	// Nick change after registration: the line must come from the OLD hostmask
	std::string	nickMsg = ":" + client->getHostmask() + " NICK :" + params[0];
	client->setNickname(params[0]);

	// Notify the client itself + everyone sharing a channel with it, once each
	std::set<Client*>	recipients;
	recipients.insert(client);
	for (std::map<std::string, Channel*>::iterator it = _channels.begin(); it != _channels.end(); ++it) {
		if (!it->second->isChannelMember(client))
			continue ;
		const std::map<int, Client*>	&members = it->second->getMembers();
		for (std::map<int, Client*>::const_iterator m = members.begin(); m != members.end(); ++m)
			recipients.insert(m->second);
	}
	for (std::set<Client*>::iterator r = recipients.begin(); r != recipients.end(); ++r)
		sendToClientBuffer(*r, nickMsg);
}

void	IrcServer::handleUser(Client* client, const std::vector<std::string>& params) {
	if (params.size() < 4) {
		formatAndSend(client, NULL, NULL, " USER" ERR_NEEDMOREPARAMS_MSG, ERR_NEEDMOREPARAMS_CODE);
		return;
	}
	client->setUsername(params[0]);
	client->setRealname(params[3]);
	checkAndRegister(client);
}

void	IrcServer::handlePing(Client* client, const std::vector<std::string>& params) {
	std::string target = params.empty() ? "ircserv" : params[0];
	sendToClientBuffer(client, ":ircserv PONG ircserv :" + target);
}

// Syntax: JOIN #channel
void IrcServer::handleJoin(Client* client, const std::vector<std::string>& params) {
	if (params.empty()) {
		formatAndSend(client, NULL, NULL, " JOIN" ERR_NEEDMOREPARAMS_MSG, ERR_NEEDMOREPARAMS_CODE);
		return;
	}

	std::string chanName = params[0];
	if (chanName.empty() || chanName[0] != '#') {
		formatAndSend(client, NULL, NULL, " " + chanName + ERR_NOSUCHCHANNEL_MSG, ERR_NOSUCHCHANNEL_CODE);
		return;
	}

	bool	isFirst = false;
	if (_channels.find(chanName) == _channels.end()) {
		_channels[chanName] = new Channel(chanName);
		isFirst = true;
	}
	Channel* chan = _channels[chanName];
	std::string	code;
	std::string	msg;
	std::string	optionalKey = (params.size() > 1) ? ((params[1].empty()) ? std::string() : params[1]) : std::string();
	if (!chan->canBeJoined(client, &code, &msg, optionalKey)) {
		formatAndSend(client, NULL, NULL, msg, code);
		return ;
	}
	chan->addMember(client);
	if (isFirst)
		chan->addOperator(client);

	std::string joinMsg = ":" + client->getHostmask() + " JOIN " + chanName;
	const std::map<int, Client*>& members = chan->getMembers();
	for (std::map<int, Client*>::const_iterator m = members.begin(); m != members.end(); ++m)
		sendToClientBuffer(m->second, joinMsg);

	if (chan->getTopic().empty()) {
		formatAndSend(client, NULL, NULL, " " + chanName + RPL_NOTOPIC_MSG, RPL_NOTOPIC_CODE);
	} else {
		formatAndSend(client, NULL, NULL, " " + chanName + " :" + chan->getTopic(), RPL_TOPIC_CODE);
	}

	formatAndSend(client, NULL, NULL, " = " + chanName + " :" + chan->getMemberListString(), RPL_NAMREPLY_CODE);
	formatAndSend(client, NULL, NULL, " " + chanName + RPL_ENDOFNAMES_MSG, RPL_ENDOFNAMES_CODE);

}

// Syntax: PRIVMSG nickname :msg
void	IrcServer::handlePrivmsg(Client* client, const std::vector<std::string>& params) {
	if (params.empty() || params[0].empty()) {
		formatAndSend(client, NULL, NULL, ERR_NORECIPIENT_MSG, ERR_NORECIPIENT_CODE);
		return;
	}
	if (params.size() < 2 || params[1].empty()) {
		formatAndSend(client, NULL, NULL, ERR_NOTEXTTOSEND_MSG, ERR_NOTEXTTOSEND_CODE);
		return;
	}

	if (params[0][0] == '#') {
		handleChannelMsg(client, params);
		return ;
	}

	Client	*receiver = findClientByNick(params[0]);
	if (!receiver) {
		formatAndSend(client, NULL, NULL, " " + params[0] + ERR_NOSUCHNICK_MSG, ERR_NOSUCHNICK_CODE);
		return ;
	}
	formatAndSend(receiver, client, NULL, " :" + params[1], "PRIVMSG");
}

// Syntax: PRIVMSG #channel :msg
void	IrcServer::handleChannelMsg(Client* client, const std::vector<std::string>& params) {
	std::string	channelName = params[0];
	std::map<std::string, Channel*>::iterator it = _channels.find(channelName);
	if (it == _channels.end()) {
		formatAndSend(client, NULL, NULL, " " + channelName + ERR_NOSUCHCHANNEL_MSG, ERR_NOSUCHCHANNEL_CODE);
		return;
	}
	Channel* channel = it->second;
	if (!channel->isChannelMember(client)) {
		formatAndSend(client, NULL, NULL, " " + channelName + ERR_CANNOTSENDTOCHAN_MSG, ERR_CANNOTSENDTOCHAN_CODE);
		return ;
	}
	formatAndSend(NULL, client, channel, " :" + params[1], "PRIVMSG");
}

bool	IrcServer::getInfo(
	Client *client, Channel **channel, Client **target, const std::string &cName, const std::string &tName, bool needOp, bool tMember, bool needTarget
) {
	*channel = NULL;
	*target = NULL;

	std::map<std::string, Channel*>::iterator it = _channels.find(cName);
	if (it == _channels.end()) {
		formatAndSend(client, NULL, NULL, " " + cName + ERR_NOSUCHCHANNEL_MSG, ERR_NOSUCHCHANNEL_CODE);
		return false;
	}
	Channel	*chan = it->second;
	if (needOp || chan->isInviteOnly()) {
		if (!chan->isOperator(client)) {
			formatAndSend(client, NULL, NULL, " " + chan->getName() + ERR_CHANOPRIVSNEEDED_MSG, ERR_CHANOPRIVSNEEDED_CODE);
			return false;
		}
	}

	Client	*clientTarget = findClientByNick(tName);
	if (!clientTarget && needTarget) {
		formatAndSend(client, NULL, NULL, " " + tName + ERR_NOSUCHNICK_MSG, ERR_NOSUCHNICK_CODE);
		return false;
	}
	if (tMember && needTarget) {
		if (!chan->isChannelMember(clientTarget)) {
			formatAndSend(client, NULL, NULL, " " + clientTarget->getNickname() + " " + chan->getName()
								+ ERR_USERNOTINCHANNEL_MSG, ERR_USERNOTINCHANNEL_CODE);
			return false;
		}
	}

	*channel = chan;
	*target = clientTarget;
	return true;
}

// Syntax: MODE #channel|nickname [[+|-]modechars [parameters]]
void	IrcServer::handleMode(Client* client, const std::vector<std::string>& params) {
	if (params.empty()) {
		formatAndSend(client, NULL, NULL, " MODE" ERR_NEEDMOREPARAMS_MSG, ERR_NEEDMOREPARAMS_CODE);
		return;
	}

	if (params.size() == 1) {
		std::map<std::string, Channel*>::iterator it = _channels.find(params[0]);
		if (it == _channels.end()) {
			formatAndSend(client, NULL, NULL, " " + params[0] + ERR_NOSUCHCHANNEL_MSG, ERR_NOSUCHCHANNEL_CODE);
			return ;
		}
		formatAndSend(client, NULL, NULL, " " + it->second->getName() + " " + it->second->getModeString(), RPL_CHANNELMODEIS_CODE);
		return ;
	}

	Client	*unused;
	Channel *channel;
	if (!getInfo(client, &channel, &unused, params[0], "", true, false, false))
		return ;

	std::string	changes = applyChannelModes(client, channel, params);
	if (!changes.empty())
		formatAndSend(NULL, client, channel, " " + changes, "MODE");
}

// Walks the MODE string (params[1]), applies each mode to the channel and
// returns the successfully applied changes (empty if none)
std::string	IrcServer::applyChannelModes(Client* client, Channel* channel, const std::vector<std::string>& params) {
	const std::string		&modes = params[1];
	size_t					argIdx = 2;
	char					sign = '+';
	char					lastAppliedSign = 0;
	std::string				applied;
	std::string				appliedArgs;
	Channel::t_modeEntry	*modeCmds = Channel::getModeCmds();

	for (size_t i = 0; i < modes.size(); i++) {
		char	c = modes[i];
		if (c == '+' || c == '-') {
			sign = c;
			continue ;
		}

		int	idx = -1;
		for (int j = 0; modeCmds[j].funct; j++) {
			if (modeCmds[j].c == c) {
				idx = j;
				break ;
			}
		}
		if (idx == -1) {
			formatAndSend(client, NULL, NULL, " " + std::string(1, c) + ERR_UNKNOWNMODE_MSG, ERR_UNKNOWNMODE_CODE);
			continue ;
		}

		std::string	arg;
		if (Channel::modeNeedsArg(sign, c)) {
			if (argIdx >= params.size() || params[argIdx].empty()) {
				formatAndSend(client, NULL, NULL, " MODE" ERR_NEEDMOREPARAMS_MSG, ERR_NEEDMOREPARAMS_CODE);
				continue ;
			}
			arg = params[argIdx++];
		}

		t_modeCmd	cmd = {sign, c};
		if (!(channel->*modeCmds[idx].funct)(*this, client, cmd, arg))
			continue ;

		if (sign != lastAppliedSign) {
			applied += sign;
			lastAppliedSign = sign;
		}
		applied += c;
		if (!arg.empty())
			appliedArgs += " " + arg;
	}

	if (applied.empty())
		return "";
	return applied + appliedArgs;
}

// Syntax: KICK #channel nickname [:comment]
void	IrcServer::handleKick(Client* client, const std::vector<std::string>& params) {
	if (params.size() < 2) {
		formatAndSend(client, NULL, NULL, " KICK" ERR_NEEDMOREPARAMS_MSG, ERR_NEEDMOREPARAMS_CODE);
		return;
	}

	Channel* channel;
	Client	*clientTarget;

	if (!getInfo(client, &channel, &clientTarget, params[0], params[1], true, true, true))
		return ;

	std::string	comment = client->getNickname();
	if (params.size() > 2 && !params[2].empty())
		comment = params[2];

	std::string	msg = " " + clientTarget->getNickname() + " :" + comment;
	formatAndSend(NULL, client, channel, msg, "KICK");
	exitChannel(clientTarget, channel);
}

// Syntax: INVITE nickname #channel
void	IrcServer::handleInvite(Client* client, const std::vector<std::string>& params) {
	if (params.size() < 2) {
		formatAndSend(client, NULL, NULL, " INVITE" ERR_NEEDMOREPARAMS_MSG, ERR_NEEDMOREPARAMS_CODE);
		return;
	}

	Channel	*channel = NULL;
	Client	*targetClient = NULL;
	if (!getInfo(client, &channel, &targetClient, params[1], params[0], false, false, true))
		return ;

	channel->addInvite(targetClient);
	formatAndSend(client, NULL, NULL, " " + targetClient->getNickname() + " " + channel->getName(), RPL_INVITING_CODE);
	std::string	msg = " :" + channel->getName();
	formatAndSend(targetClient, client, NULL, msg, "INVITE");
}

// Syntax: TOPIC #channel [newtopic]
void	IrcServer::handleTopic(Client* client, const std::vector<std::string>& params) {
	if (params.size() < 1) {
		formatAndSend(client, NULL, NULL, " TOPIC" ERR_NEEDMOREPARAMS_MSG, ERR_NEEDMOREPARAMS_CODE);
		return ;
	}

	std::map<std::string, Channel*>::iterator it = _channels.find(params[0]);
	if (it == _channels.end()) {
		formatAndSend(client, NULL, NULL, " " + params[0] + ERR_NOSUCHCHANNEL_MSG, ERR_NOSUCHCHANNEL_CODE);
		return ;
	}
	Channel	*channel = it->second;

	if (params.size() == 1) {
		std::string	topic = channel->getTopic();
		if (topic.empty()) {
			formatAndSend(client, NULL, NULL, " " + channel->getName() + RPL_NOTOPIC_MSG, RPL_NOTOPIC_CODE);
			return ;
		}
		formatAndSend(client, NULL, NULL, " " + channel->getName() + " :" + topic, RPL_TOPIC_CODE);
		return ;
	}

	if (channel->isRestrictedTopic() && !channel->isOperator(client)) {
		formatAndSend(client, NULL, NULL, " " + channel->getName() + ERR_CHANOPRIVSNEEDED_MSG, ERR_CHANOPRIVSNEEDED_CODE);
		return ;
	}
	channel->setTopic(params[1]);
	formatAndSend(NULL, client, channel, " :" + params[1], "TOPIC");
}