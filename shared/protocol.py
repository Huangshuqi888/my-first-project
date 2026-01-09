# 共享协议定义
# 音乐服务协议 v1.0

# 匹配类型枚举
class MatchType:
    EXACT = "exact"       # 精确匹配
    FUZZY = "fuzzy"       # 模糊匹配
    NOT_FOUND = "not_found" # 未找到
    NEED_CONFIRM = "need_confirm" # 需要确认

# 动作类型枚举
class ActionType:
    PLAY = "play"
    PAUSE = "pause"
    NEXT = "next"
    VOLUME = "volume"
    SEARCH = "search"
    ERROR = "error"
    CONFIRM = "confirm"

# 统一响应结构
class MusicResponse:
    def __init__(self):
        self.action = ""          # 动作类型
        self.match_type = ""       # 匹配类型
        self.original_query = ""    # 原始查询
        self.matched_song = ""     # 匹配到的歌曲
        self.similarity = 0.0      # 相似度
        self.message = ""          # 显示给用户的消息
        self.success = False        # 是否成功
        self.data = {}            # 额外数据

    def to_json(self):
        return {
            "action": self.action,
            "match_type": self.match_type,
            "original_query": self.original_query,
            "matched_song": self.matched_song,
            "similarity": self.similarity,
            "message": self.message,
            "success": self.success,
            "data": self.data
        }
