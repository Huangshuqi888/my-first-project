# 搜索逻辑改进
import re
import difflib

def clean_query(query):
    """清理查询字符串，去除标点符号"""
    # 去除常见的中文和英文标点符号
    query = query.strip()
    query = re.sub(r'[。，.,!！?？、]', '', query)
    return query

def extract_song_name(song_full_name):
    """从完整的歌曲名中提取歌曲名部分"""
    # 如果包含" - "，则取后半部分
    if ' - ' in song_full_name:
        return song_full_name.split(' - ')[1]
    return song_full_name

def fuzzy_match(query, song_name, threshold=0.6):
    """模糊匹配算法"""
    # 清理查询和歌曲名
    query_clean = clean_query(query).lower()
    song_clean = clean_query(song_name).lower()

    # 计算相似度
    similarity = difflib.SequenceMatcher(None, query_clean, song_clean).ratio()
    return similarity >= threshold

def search_local_music(query, music_cache):
    """改进的音乐搜索函数"""
    # 清理查询字符串
    query_clean = clean_query(query)
    query_lower = query_clean.lower()

    matches = []

    for song in music_cache:
        song_name = song['name']
        song_name_only = extract_song_name(song_name)

        # 1. 完全匹配（清理后的查询在完整歌曲名中）
        if query_lower in song_name.lower():
            matches.append((song, 1.0))  # 完全匹配，权重1.0
            continue

        # 2. 部分匹配（清理后的查询在歌曲名部分中）
        if query_lower in song_name_only.lower():
            matches.append((song, 0.9))  # 部分匹配，权重0.9
            continue

        # 3. 模糊匹配（基于相似度）
        if fuzzy_match(query_clean, song_name_only):
            similarity = difflib.SequenceMatcher(None, query_clean, song_name_only).ratio()
            matches.append((song, similarity))  # 模糊匹配，权重为相似度

    # 按权重排序
    matches.sort(key=lambda x: x[1], reverse=True)

    # 只返回歌曲对象，不包含权重
    return [match[0] for match in matches]

# 测试示例
if __name__ == "__main__":
    # 模拟音乐库
    music_cache = [
        {"name": "郭兰英 - 我的祖国", "path": "/path/to/我的祖国.mp3"},
        {"name": "单依纯 - 永不失联的爱", "path": "/path/to/永不失联的爱.mp3"},
        {"name": "刀郎 - 西海情歌", "path": "/path/to/西海情歌.mp3"},
    ]

    # 测试查询
    test_queries = [
        "我的祖国。",
        "永不失眠的爱。",
        "西海情歌吧",
        "播放我的祖国",
    ]

    for query in test_queries:
        print(f"查询: '{query}'")
        matches = search_local_music(query, music_cache)
        if matches:
            print(f"  找到匹配: {matches[0]['name']}")
        else:
            print("  未找到匹配")
        print()
