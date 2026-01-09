# 搜索改进集成指南

## 第一步：理解关键函数签名

server_search_fix.py 中的关键函数：

```python
def clean_query(query):
    """清理查询字符串，去除标点符号"""
    query = query.strip()
    query = re.sub(r'[。，.,!！?？、]', '', query)
    return query

def extract_song_name(song_full_name):
    """从完整的歌曲名中提取歌曲名部分"""
    if ' - ' in song_full_name:
        return song_full_name.split(' - ')[1]
    return song_full_name

def fuzzy_match(query, song_name, threshold=0.6):
    """模糊匹配算法"""
    query_clean = clean_query(query).lower()
    song_clean = clean_query(song_name).lower()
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
            matches.append((song, 1.0))
            continue

        # 2. 部分匹配（清理后的查询在歌曲名部分中）
        if query_lower in song_name_only.lower():
            matches.append((song, 0.9))
            continue

        # 3. 模糊匹配（基于相似度）
        if fuzzy_match(query_clean, song_name_only):
            similarity = difflib.SequenceMatcher(None, query_clean, song_name_only).ratio()
            matches.append((song, similarity))

    # 按权重排序
    matches.sort(key=lambda x: x[1], reverse=True)

    # 只返回歌曲对象，不包含权重
    return [match[0] for match in matches]
```

## 第二步：集成到主服务器

### 方式A：直接替换函数

在 server.py 文件开头添加：

```python
# 导入改进的搜索函数
from server_search_fix import search_local_music
```

### 方式B：修改现有函数

找到 server.py 中的 search_local_music 函数，替换为：

```python
def search_local_music(query):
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
            matches.append((song, 1.0))
            continue

        # 2. 部分匹配（清理后的查询在歌曲名部分中）
        if query_lower in song_name_only.lower():
            matches.append((song, 0.9))
            continue

        # 3. 模糊匹配（基于相似度）
        if fuzzy_match(query_clean, song_name_only):
            similarity = difflib.SequenceMatcher(None, query_clean, song_name_only).ratio()
            matches.append((song, similarity))

    # 按权重排序
    matches.sort(key=lambda x: x[1], reverse=True)

    # 只返回歌曲对象，不包含权重
    return [match[0] for match in matches]

def clean_query(query):
    """清理查询字符串，去除标点符号"""
    query = query.strip()
    query = re.sub(r'[。，.,!！?？、]', '', query)
    return query

def extract_song_name(song_full_name):
    """从完整的歌曲名中提取歌曲名部分"""
    if ' - ' in song_full_name:
        return song_full_name.split(' - ')[1]
    return song_full_name

def fuzzy_match(query, song_name, threshold=0.6):
    """模糊匹配算法"""
    query_clean = clean_query(query).lower()
    song_clean = clean_query(song_name).lower()
    similarity = difflib.SequenceMatcher(None, query_clean, song_clean).ratio()
    return similarity >= threshold
```

## 第三步：关键修改点

### 1. 标点清理

```python
def clean_query(query):
    # 移除中文和英文标点
    import re
    query = re.sub(r'[。，.,!！?？、]', '', query)
    query = query.strip()
    return query
```

### 2. 艺术家信息处理

```python
# 对于 "郭兰英 - 我的祖国" 格式，提取 "我的祖国"
if ' - ' in song_name:
    artist, pure_song = song_name.split(' - ', 1)
    # 在 pure_song 中搜索
```

### 3. 相似度匹配

```python
# 使用模糊匹配处理微小差异
from difflib import SequenceMatcher

def similarity(a, b):
    return SequenceMatcher(None, a.lower(), b.lower()).ratio()
```

## 第四步：测试

测试以下查询，确保它们能正确匹配：

1. "我的祖国。" → 应该匹配 "郭兰英 - 我的祖国"
2. "永不失眠的爱。" → 应该匹配 "单依纯 - 永不失联的爱"
3. "西海情歌吧" → 应该匹配 "刀郎 - 西海情歌"
