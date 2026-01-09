void Protocol::SendCustomText(const std::string& text) {
    std::string message = "{\"session_id\":\"" + session_id_ + "\",\"type\":\"text\",\"text\":\"" + text + "\"}";
    SendText(message);
}
