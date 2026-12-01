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

		// Standard RFC 1459 registration sequence
		sendToClientBuffer(client, ":ircserv 001 " + nick + " :Welcome to the ft_irc Network " + nick);
		sendToClientBuffer(client, ":ircserv 002 " + nick + " :Your host is ircserv, running version 1.0");
		sendToClientBuffer(client, ":ircserv 003 " + nick + " :This server was created today");
		sendToClientBuffer(client, ":ircserv 004 " + nick + " ircserv 1.0 io itkol");
	}
}

void	IrcServer::handlePass(Client* client, const std::vector<std::string>& params) {
	if (client->isRegistered()) {
		sendToClientBuffer(client, ":ircserv 462 * :You may not reregister");
		return;
	}
	if (params.empty()) {
		sendToClientBuffer(client, ":ircserv 461 * PASS :Not enough parameters");
		return;
	}
	if (params[0] == _password) {
		client->setHasGivenPassword(true);
	} else {
		sendToClientBuffer(client, ":ircserv 464 * :Password incorrect");
		return ;
	}
}

void	IrcServer::handleNick(Client* client, const std::vector<std::string>& params) {
	if (params.empty()) {
		sendToClientBuffer(client, ":ircserv 431 * :No nickname given");
		return;
	}
	if (!checkNickFormat(params[0])) {
		sendToClientBuffer(client, std::string(ERR_ERRONEUSNICKNAME_CODE) + "* " + params[0] + ERR_ERRONEUSNICKNAME_MSG);
		return ;
	}
	Client *existing = findClientByNick(params[0]);
	if (existing && existing != client) {
		sendToClientBuffer(client, std::string(ERR_NICKINUSE_CODE) + "* " + params[0] + ERR_NICKINUSE_MSG);
		return ;
	}
	if (existing == client && client->getNickname() == params[0])
		return ; // same nick, nothing to do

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
		sendToClientBuffer(client, std::string(ERR_NEEDMOREPARAMS_CODE) + "* USER" + ERR_NEEDMOREPARAMS_MSG);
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
		sendToClientBuffer(client, ERR_NEEDMOREPARAMS_CODE + client->getNickname() + " JOIN" + ERR_NEEDMOREPARAMS_MSG);
		return;
	}

	std::string chanName = params[0];
	if (chanName.empty() || chanName[0] != '#') {
		sendToClientBuffer(client, ERR_NOSUCHCHANNEL_CODE + client->getNickname() + " " + chanName + ERR_NOSUCHCHANNEL_MSG);
		return;
	}

	bool	isFirst = false;
	// Retrieve or create the channel
	if (_channels.find(chanName) == _channels.end()) {
		_channels[chanName] = new Channel(chanName);
		isFirst = true;
	}
	Channel* chan = _channels[chanName];
	// Check if user can join channel
	// pass key as param
	std::string	msg = "";
	std::string	optionalKey = (params.size() > 1) ? ((params[1].empty()) ? std::string() : params[1]) : std::string();
	if (!chan->canBeJoined(client, &msg, optionalKey)) {
		sendToClientBuffer(client, msg);
		return ;
	}
	chan->addMember(client);
	if (isFirst)
		chan->addOperator(client);

	// Broadcast JOIN notification to channel members
	std::string joinMsg = ":" + client->getHostmask() + " JOIN " + chanName;
	const std::map<int, Client*>& members = chan->getMembers();
	for (std::map<int, Client*>::const_iterator m = members.begin(); m != members.end(); ++m)
		sendToClientBuffer(m->second, joinMsg);

	// Send Channel Topic (331 or 332)
	if (chan->getTopic().empty()) {
		sendToClientBuffer(client, ":ircserv 331 " + client->getNickname() + " " + chanName + " :No topic is set");
	} else {
		sendToClientBuffer(client, ":ircserv 332 " + client->getNickname() + " " + chanName + " :" + chan->getTopic());
	}

	// Send Member List (353) & End of /NAMES (366)
	sendToClientBuffer(client, ":ircserv 353 " + client->getNickname() + " = " + chanName + " :" + chan->getMemberListString());
	sendToClientBuffer(client, ":ircserv 366 " + client->getNickname() + " " + chanName + " :End of /NAMES list");

}

// Syntax: PRIVMSG nickname :msg
void	IrcServer::handlePrivmsg(Client* client, const std::vector<std::string>& params) {
	if (params.empty() || params[0].empty()) {
		sendToClientBuffer(client, ERR_NORECIPIENT_CODE + client->getNickname() + ERR_NORECIPIENT_MSG);
		return;
	}
	if (params.size() < 2 || params[1].empty()) {
		sendToClientBuffer(client, ERR_NOTEXTTOSEND_CODE + client->getNickname() + ERR_NOTEXTTOSEND_MSG);
		return;
	}

	if (params[0][0] == '#') {
		handleChannelMsg(client, params);
		return ;
	}

	Client	*reciever = findClientByNick(params[0]);
	if (!reciever) {
		sendToClientBuffer(client, ERR_NOSUCHNICK_CODE + client->getNickname() + " " + params[0] + ERR_NOSUCHNICK_MSG);
		return ;
	}
	formatAndSend(reciever, client, NULL, " :" + params[1], "PRIVMSG");
}

// Syntax: PRIVMSG #channel :msg
void	IrcServer::handleChannelMsg(Client* client, const std::vector<std::string>& params) {
	std::string	channelName = params[0];
	std::map<std::string, Channel*>::iterator it = _channels.find(channelName);
	if (it == _channels.end()) {
		sendToClientBuffer(client, ERR_NOSUCHCHANNEL_CODE + client->getNickname() + " " + channelName + ERR_NOSUCHCHANNEL_MSG);
		return;
	}
	Channel* channel = it->second;
	if (!channel->isChannelMember(client)) {
		sendToClientBuffer(client, ERR_CANNOTSENDTOCHAN_CODE + client->getNickname() + " " + channelName + ERR_CANNOTSENDTOCHAN_MSG);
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
		sendToClientBuffer(client, ERR_NOSUCHCHANNEL_CODE + client->getNickname() + " " + cName + ERR_NOSUCHCHANNEL_MSG);
		return false;
	}
	Channel	*chan = it->second;
	if (needOp || chan->isInviteOnly()) {
		if (!chan->isOperator(client)) {
			sendToClientBuffer(client, ERR_CHANOPRIVSNEEDED_CODE + client->getNickname() + " " + chan->getName() + ERR_CHANOPRIVSNEEDED_MSG);
			return false;
		}
	}

	Client	*clientTarget = findClientByNick(tName);
	if (!clientTarget && needTarget) {
		sendToClientBuffer(client, ERR_NOSUCHNICK_CODE + client->getNickname() + " " + tName + ERR_NOSUCHNICK_MSG);
		return false;
	}
	if (tMember && needTarget) {
		if (!chan->isChannelMember(clientTarget)) {
			sendToClientBuffer(client, ERR_USERNOTINCHANNEL_CODE + client->getNickname() + " " + clientTarget->getNickname()
								+ " " + chan->getName() + ERR_USERNOTINCHANNEL_MSG);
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
		sendToClientBuffer(client, ERR_NEEDMOREPARAMS_CODE + client->getNickname() + " MODE" + ERR_NEEDMOREPARAMS_MSG);
		return;
	}

	if (params.size() == 1) {
		std::map<std::string, Channel*>::iterator it = _channels.find(params[0]);
		if (it == _channels.end()) {
			sendToClientBuffer(client, ERR_NOSUCHCHANNEL_CODE + client->getNickname() + " " + params[0] + ERR_NOSUCHCHANNEL_MSG);
			return ;
		}
		std::string msg = RPL_CHANNELMODEIS_CODE + client->getNickname() + " " + it->second->getName() + " " + it->second->getModeString();
		sendToClientBuffer(client, msg);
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
			sendToClientBuffer(client, ERR_UNKNOWNMODE_CODE + client->getNickname() + " " + c + ERR_UNKNOWNMODE_MSG);
			continue ;
		}

		std::string	arg;
		if (Channel::modeNeedsArg(sign, c)) {
			if (argIdx >= params.size() || params[argIdx].empty()) {
				sendToClientBuffer(client, ERR_NEEDMOREPARAMS_CODE + client->getNickname() + " MODE" + ERR_NEEDMOREPARAMS_MSG);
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
		sendToClientBuffer(client, ERR_NEEDMOREPARAMS_CODE + client->getNickname() + " KICK" + ERR_NEEDMOREPARAMS_MSG);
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
		sendToClientBuffer(client, ERR_NEEDMOREPARAMS_CODE + client->getNickname() + " INVITE" + ERR_NEEDMOREPARAMS_MSG);
		return;
	}

	Channel	*channel = NULL;
	Client	*targetClient = NULL;
	if (!getInfo(client, &channel, &targetClient, params[1], params[0], false, false, true))
		return ;

	channel->addInvite(targetClient);
	sendToClientBuffer(client, RPL_INVITING_CODE + client->getNickname() + " " + targetClient->getNickname() + " " + channel->getName());
	std::string	msg = " :" + channel->getName();
	formatAndSend(targetClient, client, NULL, msg, " INVITE");
}

// Syntax: TOPIC #channel [newtopic]
void	IrcServer::handleTopic(Client* client, const std::vector<std::string>& params) {
	if (params.size() < 1) {
		sendToClientBuffer(client, ERR_NEEDMOREPARAMS_CODE + client->getNickname() + " TOPIC" + ERR_NEEDMOREPARAMS_MSG);
		return ;
	}

	std::map<std::string, Channel*>::iterator it = _channels.find(params[0]);
	if (it == _channels.end()) {
		sendToClientBuffer(client, ERR_NOSUCHCHANNEL_CODE + client->getNickname() + " " + params[0] + ERR_NOSUCHCHANNEL_MSG);
		return ;
	}
	Channel	*channel = it->second;

	if (params.size() == 1) {
		std::string	topic = channel->getTopic();
		if (topic.empty()) {
			sendToClientBuffer(client, RPL_NOTOPIC_CODE + client->getNickname() + " " + channel->getName() + RPL_NOTOPIC_MSG);
			return ;
		}
		sendToClientBuffer(client, RPL_TOPIC_CODE + client->getNickname() + " " + channel->getName() + " :" + topic);
		return ;
	}

	if (channel->isRestrictedTopic() && !channel->isOperator(client)) {
		sendToClientBuffer(client, ERR_CHANOPRIVSNEEDED_CODE + client->getNickname() + " " + channel->getName() + ERR_CHANOPRIVSNEEDED_MSG);
		return ;
	}
	channel->setTopic(params[1]);
	formatAndSend(NULL, client, channel, " :" + params[1], "TOPIC");
}