# 智能音乐服务器 - 修复版
import os
import json
import re
import difflib
import logging
from pathlib import Path
from flask import Flask, request, jsonify, send_file, render_template_string

# 配置日志
logging.basicConfig(level=logging.DEBUG, format='%(asctime)s - %(levelname)s - %(message)s')
logger = logging.getLogger(__name__)

# 创建Flask应用
app = Flask(__name__)

# 音乐文件目录
MUSIC_DIR = "D:/Melophile"
music_cache = []

def clean_song_name(song_name):
    """清理歌曲名，移除标点符号和空格"""
    # 移除标点符号
    cleaned = re.sub(r'[。，.,!！?？\s-]', '', song_name)
    return cleaned.lower()

def fuzzy_match(query, song_name):
    """模糊匹配算法"""
    # 清理查询和歌曲名
    query_clean = clean_song_name(query)
    song_clean = clean_song_name(song_name)

    # 使用相似度匹配
    similarity = difflib.SequenceMatcher(None, query_clean, song_clean).ratio()
    logger.debug(f"模糊匹配: 查询='{query_clean}' vs 歌曲='{song_clean}', 相似度={similarity:.2f}")

    return similarity > 0.6  # 60%相似度就认为匹配

def search_local_music(query):
    """搜索本地音乐"""
    if not query:
        return []

    # 清理查询字符串，移除标点符号
    query_clean = re.sub(r'[。，.,!！?？]', '', query).strip()
    logger.debug(f"🔍 [DEBUG] 清理后的查询: '{query_clean}'")

    matches = []

    for song in music_cache:
        song_name = song['name']

        # 1. 完全匹配（不含艺术家）
        if query_clean.lower() in song_name.lower():
            logger.debug(f"✅ [DEBUG] 完全匹配: '{query_clean}' in '{song_name}'")
            matches.append(song)
            continue

        # 2. 部分匹配（只匹配歌曲名部分，忽略艺术家）
        if ' - ' in song_name:
            song_part = song_name.split(' - ')[1]
            if query_clean.lower() in song_part.lower():
                logger.debug(f"✅ [DEBUG] 歌曲名匹配: '{query_clean}' in '{song_part}'")
                matches.append(song)
                continue

        # 3. 去掉括号内容后匹配
        if '(' in song_name:
            song_no_brackets = re.sub(r'\([^)]*\)', '', song_name)
            if query_clean.lower() in song_no_brackets.lower():
                logger.debug(f"✅ [DEBUG] 去括号匹配: '{query_clean}' in '{song_no_brackets}'")
                matches.append(song)
                continue

        # 4. 模糊匹配
        if fuzzy_match(query_clean, song_name):
            logger.debug(f"✅ [DEBUG] 模糊匹配: '{query_clean}' ~ '{song_name}'")
            matches.append(song)

    return matches

def scan_music_directory():
    """扫描音乐目录"""
    global music_cache
    music_cache = []

    if not os.path.exists(MUSIC_DIR):
        logger.error(f"音乐目录不存在: {MUSIC_DIR}")
        return

    logger.info(f"开始扫描音乐目录: {MUSIC_DIR}")

    # 支持的音乐文件格式
    supported_formats = ['.mp3', '.flac', '.wav', '.m4a', '.ogg']

    # 扫描目录
    for root, _, files in os.walk(MUSIC_DIR):
        for file in files:
            file_path = os.path.join(root, file)
            file_ext = os.path.splitext(file)[1].lower()

            if file_ext in supported_formats:
                # 提取文件名（不含扩展名）
                file_name = os.path.splitext(file)[0]

                # 添加到音乐缓存
                music_cache.append({
                    'name': file_name,
                    'path': file_path,
                    'size': os.path.getsize(file_path)
                })

    logger.info(f"🎵 总共扫描到 {len(music_cache)} 首音乐")

def process_voice_command(command):
    """处理语音命令"""
    if not command:
        return {'success': False, 'message': '命令为空'}

    # 转换为小写进行处理
    command_lower = command.lower()
    logger.debug(f"🔍 [DEBUG] 收到原始命令: {command}")
    logger.debug(f"🎯 [DEBUG] 转换为小写后的命令: {command_lower}")

    # 检查是否包含播放命令
    is_play_command = '播放' in command_lower
    logger.debug(f"🎵 [DEBUG] 检查是否包含播放命令: {is_play_command}")

    # 拆分命令，提取歌曲名
    if is_play_command:
        # 使用正则表达式拆分，更精确
        parts = re.split(r'播放', command, 1)
        logger.debug(f"🔧 [DEBUG] 拆分命令结果: {parts}")

        if len(parts) > 1:
            song_name = parts[1].strip()
            # 移除标点符号
            song_name = re.sub(r'[。，.,!！?？]', '', song_name).strip()
            logger.debug(f"🎯 [DEBUG] 提取的歌曲名: '{song_name}'")

            # 搜索音乐
            search_results = search_local_music(song_name)
            logger.debug(f"🔍 [DEBUG] 开始搜索歌曲: {song_name}")
            logger.debug(f"📚 [DEBUG] 音乐缓存中共有 {len(music_cache)} 首歌曲")

            # 记录搜索过程
            for i, song in enumerate(music_cache):
                logger.debug(f"🔎 [DEBUG] 检查歌曲 {i+1}/{len(music_cache)}: '{song['name']}'")

                # 检查是否匹配
                if song_name.lower() in song['name'].lower():
                    logger.debug(f"✅ [DEBUG] 找到匹配 (部分匹配): '{song['name']}'")
                    search_results.append(song)
                elif ' - ' in song['name']:
                    song_part = song['name'].split(' - ')[1]
                    if song_name.lower() in song_part.lower():
                        logger.debug(f"✅ [DEBUG] 找到匹配 (歌曲名匹配): '{song['name']}'")
                        search_results.append(song)

            logger.debug(f"🔍 [DEBUG] 共找到 {len(search_results)} 首匹配的歌曲")

            if search_results:
                # 选择最佳匹配
                best_match = search_results[0]
                logger.debug(f"🎵 [DEBUG] 选择最佳匹配: '{best_match['name']}' (ID: {hash(best_match['name'])})")

                # 生成播放URL
                play_url = f"http://192.168.10.103:5000/file?path={best_match['path'].replace('\', '%5C').replace(':', '%3A').replace(' ', '%20')}"
                web_player_url = f"http://192.168.10.103:5000/modern_player?play={best_match['name'].replace(' ', '%20')}"

                logger.debug(f"🔗 [DEBUG] 生成播放URL: {play_url}")

                # 返回成功响应
                result = {
                    'action': 'play',
                    'message': f"开始播放: {best_match['name']}",
                    'song': best_match['name'],
                    'direct_url': play_url,
                    'web_player_url': web_player_url,
                    'success': True
                }

                logger.debug(f"📤 [DEBUG] 准备返回成功响应: {result}")
                return result
            else:
                # 没有找到匹配的歌曲
                result = {
                    'action': 'search',
                    'message': f"没找到歌曲: {song_name}。",
                    'suggestion': "试试说：播放半山听雨",
                    'success': True
                }

                logger.debug(f"❌ [DEBUG] 未找到歌曲，准备返回响应: {result}")
                return result

    # 如果不是播放命令或没有找到歌曲，返回默认响应
    return {
        'action': 'unknown',
        'message': '无法识别的命令',
        'success': False
    }

# HTML模板
HTML_TEMPLATE = """
<!DOCTYPE html>
<html lang="zh-CN">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>智能音乐服务器</title>
    <style>
        body {
            font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;
            margin: 0;
            padding: 20px;
            background-color: #f5f5f5;
            color: #333;
        }
        .container {
            max-width: 1200px;
            margin: 0 auto;
            background-color: white;
            padding: 30px;
            border-radius: 10px;
            box-shadow: 0 0 20px rgba(0,0,0,0.1);
        }
        h1 {
            color: #2c3e50;
            text-align: center;
            margin-bottom: 30px;
        }
        .search-box {
            display: flex;
            margin-bottom: 20px;
        }
        .search-box input {
            flex: 1;
            padding: 12px;
            border: 1px solid #ddd;
            border-radius: 4px 0 0 4px;
            font-size: 16px;
        }
        .search-box button {
            padding: 12px 20px;
            background-color: #3498db;
            color: white;
            border: none;
            border-radius: 0 4px 4px 0;
            cursor: pointer;
            transition: background-color 0.3s;
        }
        .search-box button:hover {
            background-color: #2980b9;
        }
        .music-list {
            display: grid;
            grid-template-columns: repeat(auto-fill, minmax(300px, 1fr));
            gap: 20px;
        }
        .music-item {
            background-color: #f8f9fa;
            padding: 15px;
            border-radius: 8px;
            box-shadow: 0 2px 5px rgba(0,0,0,0.05);
            transition: transform 0.2s;
        }
        .music-item:hover {
            transform: translateY(-5px);
            box-shadow: 0 5px 15px rgba(0,0,0,0.1);
        }
        .music-title {
            font-weight: bold;
            margin-bottom: 5px;
            color: #2c3e50;
        }
        .music-path {
            font-size: 12px;
            color: #7f8c8d;
            word-break: break-all;
        }
        .play-button {
            margin-top: 10px;
            background-color: #e74c3c;
            color: white;
            border: none;
            padding: 8px 15px;
            border-radius: 4px;
            cursor: pointer;
            transition: background-color 0.3s;
        }
        .play-button:hover {
            background-color: #c0392b;
        }
        .status {
            text-align: center;
            margin: 20px 0;
            padding: 10px;
            border-radius: 4px;
        }
        .status.success {
            background-color: #d4edda;
            color: #155724;
        }
        .status.error {
            background-color: #f8d7da;
            color: #721c24;
        }
        .voice-assistant {
            margin-top: 30px;
            padding: 20px;
            background-color: #e8f4fc;
            border-radius: 8px;
        }
        .voice-assistant h2 {
            color: #0c5460;
            margin-top: 0;
        }
        .command-box {
            margin-top: 15px;
        }
        .command-box input {
            width: 100%;
            padding: 12px;
            border: 1px solid #b6d7e8;
            border-radius: 4px;
            font-size: 16px;
        }
        .command-box button {
            margin-top: 10px;
            width: 100%;
            padding: 12px;
            background-color: #0c5460;
            color: white;
            border: none;
            border-radius: 4px;
            cursor: pointer;
            transition: background-color 0.3s;
        }
        .command-box button:hover {
            background-color: #0a3440;
        }
        .response {
            margin-top: 15px;
            padding: 10px;
            background-color: white;
            border-radius: 4px;
            white-space: pre-wrap;
        }
        .hardware-status {
            margin-top: 30px;
            padding: 20px;
            background-color: #f1f8f9;
            border-radius: 8px;
        }
        .hardware-status h2 {
            color: #0c5460;
            margin-top: 0;
        }
        .status-item {
            display: flex;
            justify-content: space-between;
            padding: 8px 0;
            border-bottom: 1px solid #e0e0e0;
        }
        .status-item:last-child {
            border-bottom: none;
        }
        .status-indicator {
            width: 12px;
            height: 12px;
            border-radius: 50%;
            display: inline-block;
            margin-right: 8px;
        }
        .status-online {
            background-color: #28a745;
        }
        .status-offline {
            background-color: #dc3545;
        }
        .status-unknown {
            background-color: #6c757d;
        }
        .version-info {
            text-align: center;
            margin-top: 20px;
            color: #6c757d;
            font-size: 14px;
        }
    </style>
</head>
<body>
    <div class="container">
        <h1>🎵 智能音乐服务器</h1>

        <div class="search-box">
            <input type="text" id="searchInput" placeholder="搜索歌曲...">
            <button onclick="searchMusic()">搜索</button>
        </div>

        <div id="statusMessage" class="status"></div>

        <div id="musicList" class="music-list"></div>

        <div class="voice-assistant">
            <h2>🎤 语音助手测试</h2>
            <div class="command-box">
                <input type="text" id="commandInput" placeholder="输入语音命令，如：播放半山听雨">
                <button onclick="sendCommand()">发送命令</button>
                <div id="commandResponse" class="response"></div>
            </div>
        </div>

        <div class="hardware-status">
            <h2>🔧 硬件状态</h2>
            <div id="hardwareStatus"></div>
        </div>

        <div class="version-info">
            智能音乐服务器 v2.0 - 支持ESP32-CAM硬件 + 语音控制
        </div>
    </div>

    <script>
        // 搜索音乐
        function searchMusic() {
            const query = document.getElementById('searchInput').value;
            if (!query) {
                showStatus('请输入搜索关键词', 'error');
                return;
            }

            fetch(`/search?name=${encodeURIComponent(query)}`)
                .then(response => response.json())
                .then(data => {
                    if (data.success && data.results.length > 0) {
                        displayMusicList(data.results);
                        showStatus(`找到 ${data.results.length} 首歌曲`, 'success');
                    } else {
                        showStatus('未找到匹配的歌曲', 'error');
                        document.getElementById('musicList').innerHTML = '';
                    }
                })
                .catch(error => {
                    showStatus('搜索失败: ' + error.message, 'error');
                });
        }

        // 显示音乐列表
        function displayMusicList(music) {
            const musicList = document.getElementById('musicList');
            musicList.innerHTML = '';

            music.forEach(item => {
                const musicItem = document.createElement('div');
                musicItem.className = 'music-item';

                musicItem.innerHTML = `
                    <div class="music-title">${item.name}</div>
                    <div class="music-path">${item.path}</div>
                    <button class="play-button" onclick="playMusic('${item.path}')">播放</button>
                `;

                musicList.appendChild(musicItem);
            });
        }

        // 播放音乐
        function playMusic(path) {
            window.open(`/file?path=${encodeURIComponent(path)}`, '_blank');
        }

        // 显示状态消息
        function showStatus(message, type) {
            const statusElement = document.getElementById('statusMessage');
            statusElement.textContent = message;
            statusElement.className = `status ${type}`;

            // 3秒后清除状态消息
            setTimeout(() => {
                statusElement.textContent = '';
                statusElement.className = 'status';
            }, 3000);
        }

        // 发送语音命令
        function sendCommand() {
            const command = document.getElementById('commandInput').value;
            if (!command) {
                return;
            }

            fetch('/api/voice/command', {
                method: 'POST',
                headers: {
                    'Content-Type': 'application/json',
                },
                body: JSON.stringify({ command: command })
            })
            .then(response => response.json())
            .then(data => {
                document.getElementById('commandResponse').textContent = JSON.stringify(data, null, 2);
            })
            .catch(error => {
                document.getElementById('commandResponse').textContent = '错误: ' + error.message;
            });
        }

        // 获取硬件状态
        function getHardwareStatus() {
            fetch('/api/hardware/status')
                .then(response => response.json())
                .then(data => {
                    displayHardwareStatus(data);
                })
                .catch(error => {
                    console.error('获取硬件状态失败:', error);
                });
        }

        // 显示硬件状态
        function displayHardwareStatus(data) {
            const statusElement = document.getElementById('hardwareStatus');
            statusElement.innerHTML = '';

            Object.entries(data).forEach(([key, value]) => {
                const statusItem = document.createElement('div');
                statusItem.className = 'status-item';

                let statusClass = 'status-unknown';
                let statusText = '未知';

                if (value === true || value === 'online') {
                    statusClass = 'status-online';
                    statusText = '在线';
                } else if (value === false || value === 'offline') {
                    statusClass = 'status-offline';
                    statusText = '离线';
                }

                statusItem.innerHTML = `
                    <div>
                        <span class="status-indicator ${statusClass}"></span>
                        ${key}
                    </div>
                    <div>${statusText}</div>
                `;

                statusElement.appendChild(statusItem);
            });
        }

        // 页面加载完成后初始化
        document.addEventListener('DOMContentLoaded', () => {
            // 加载音乐列表
            fetch('/api/music/list')
                .then(response => response.json())
                .then(data => {
                    if (data.success) {
                        displayMusicList(data.results);
                        showStatus(`共加载 ${data.results.length} 首歌曲`, 'success');
                    } else {
                        showStatus('加载音乐列表失败', 'error');
                    }
                })
                .catch(error => {
                    showStatus('加载音乐列表失败: ' + error.message, 'error');
                });

            // 获取硬件状态
            getHardwareStatus();

            // 定期更新硬件状态
            setInterval(getHardwareStatus, 30000); // 每30秒更新一次

            // 搜索框回车事件
            document.getElementById('searchInput').addEventListener('keypress', (e) => {
                if (e.key === 'Enter') {
                    searchMusic();
                }
            });

            // 命令框回车事件
            document.getElementById('commandInput').addEventListener('keypress', (e) => {
                if (e.key === 'Enter') {
                    sendCommand();
                }
            });
        });
    </script>
</body>
</html>
"""

# 路由定义
@app.route('/')
def index():
    """首页"""
    return render_template_string(HTML_TEMPLATE)

@app.route('/api/music/list')
def get_music_list():
    """获取音乐列表"""
    return jsonify({
        'success': True,
        'results': music_cache,
        'total': len(music_cache)
    })

@app.route('/search')
def search_music():
    """搜索音乐"""
    query = request.args.get('name', '')
    results = search_local_music(query)

    return jsonify({
        'success': True,
        'query': query,
        'results': results,
        'total': len(results)
    })

@app.route('/file')
def get_file():
    """获取音乐文件"""
    file_path = request.args.get('path', '')

    if not file_path or not os.path.exists(file_path):
        return "文件不存在", 404

    return send_file(file_path)

@app.route('/api/voice/command', methods=['POST'])
def voice_command():
    """处理语音命令"""
    data = request.get_json()

    if not data or 'command' not in data:
        return jsonify({
            'success': False,
            'message': '无效的请求'
        }), 400

    command = data['command']
    logger.debug(f"🔍 [DEBUG] 收到原始请求: {request.data}")
    logger.debug(f"🔍 [DEBUG] 请求JSON: {data}")
    logger.debug(f"🎯 [DEBUG] 提取的命令: '{command}'")

    # 处理命令
    result = process_voice_command(command)

    return jsonify(result)

@app.route('/api/hardware/status')
def hardware_status():
    """获取硬件状态"""
    # 这里可以添加实际的硬件状态检测逻辑
    return jsonify({
        'ESP32': 'online',
        'Camera': 'online',
        'Speaker': 'online',
        'Microphone': 'online'
    })

@app.route('/modern_player')
def modern_player():
    """现代音乐播放器界面"""
    song_name = request.args.get('play', '')

    # 简单的音乐播放器HTML
    player_html = f"""
    <!DOCTYPE html>
    <html lang="zh-CN">
    <head>
        <meta charset="UTF-8">
        <meta name="viewport" content="width=device-width, initial-scale=1.0">
        <title>音乐播放器 - {song_name}</title>
        <style>
            body {{
                font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;
                margin: 0;
                padding: 0;
                background-color: #f5f5f5;
                color: #333;
                display: flex;
                flex-direction: column;
                height: 100vh;
            }}
            .header {{
                background-color: #1a1a1a;
                color: white;
                padding: 20px;
                text-align: center;
            }}
            .player {{
                flex: 1;
                display: flex;
                flex-direction: column;
                align-items: center;
                justify-content: center;
                padding: 20px;
            }}
            .song-info {{
                text-align: center;
                margin-bottom: 20px;
            }}
            .song-title {{
                font-size: 24px;
                font-weight: bold;
                margin-bottom: 10px;
            }}
            audio {{
                width: 100%;
                max-width: 600px;
                margin-top: 20px;
            }}
            .controls {{
                display: flex;
                justify-content: center;
                margin-top: 20px;
            }}
            .control-btn {{
                background-color: #3498db;
                color: white;
                border: none;
                padding: 10px 20px;
                margin: 0 10px;
                border-radius: 4px;
                cursor: pointer;
                transition: background-color 0.3s;
            }}
            .control-btn:hover {{
                background-color: #2980b9;
            }}
            .back-btn {{
                position: absolute;
                top: 20px;
                left: 20px;
                background-color: #3498db;
                color: white;
                border: none;
                padding: 10px 15px;
                border-radius: 4px;
                cursor: pointer;
                text-decoration: none;
            }}
            .back-btn:hover {{
                background-color: #2980b9;
            }}
        </style>
    </head>
    <body>
        <div class="header">
            <a href="/" class="back-btn">返回首页</a>
            <h1>🎵 音乐播放器</h1>
        </div>

        <div class="player">
            <div class="song-info">
                <div class="song-title">{song_name}</div>
            </div>

            <audio controls autoplay>
                <source src="/search?name={song_name}" type="audio/mpeg">
                您的浏览器不支持音频播放。
            </audio>

            <div class="controls">
                <button class="control-btn" onclick="document.querySelector('audio').play()">播放</button>
                <button class="control-btn" onclick="document.querySelector('audio').pause()">暂停</button>
                <button class="control-btn" onclick="document.querySelector('audio').volume = 0.5">音量 50%</button>
            </div>
        </div>
    </body>
    </html>
    """

    return player_html

# 初始化
if __name__ == '__main__':
    # 扫描音乐目录
    scan_music_directory()

    # 启动服务器
    host = '0.0.0.0'
    port = 5000

    print(f"🎵 智能音乐服务器启动 v2.0")
    print(f"✨ 支持ESP32-CAM硬件 + 语音控制")
    print(f"📡 本地地址: http://localhost:{port}")
    print(f"📡 局域网地址: http://192.168.10.103:{port}")
    print(f"🎤 语音助手: http://192.168.10.103:{port}/voice/assistant")
    print(f"🔧 硬件状态: http://192.168.10.103:{port}/api/hardware/status")
    print(f"🎵 搜索示例: http://192.168.10.103:{port}/search?name=周杰伦")
    print("按 Ctrl+C 停止")

    app.run(host=host, port=port, debug=True)div>

        <div id="statusMessage" class="status"></div>

        <div id="musicList" class="music-list"></div>

        <div class="voice-assistant">
            <h2>🎤 语音助手测试</h2>
            <div class="command-box">
                <input type="text" id="commandInput" placeholder="输入语音命令，如：播放半山听雨">
                <button onclick="sendCommand()">发送命令</button>
                <div id="commandResponse" class="response"></div>
            </div>
        </div>

        <div class="hardware-status">
            <h2>🔧 硬件状态</h2>
            <div id="hardwareStatus"></div>
        </div>

        <div class="version-info">
            智能音乐服务器 v2.0 - 支持ESP32-CAM硬件 + 语音控制
        </div>
    </div>

    <script>
        // 搜索音乐
        function searchMusic() {
            const query = document.getElementById('searchInput').value;
            if (!query) {
                showStatus('请输入搜索关键词', 'error');
                return;
            }

            fetch(`/search?name=${encodeURIComponent(query)}`)
                .then(response => response.json())
                .then(data => {
                    if (data.success && data.results.length > 0) {
                        displayMusicList(data.results);
                        showStatus(`找到 ${data.results.length} 首歌曲`, 'success');
                    } else {
                        showStatus('未找到匹配的歌曲', 'error');
                        document.getElementById('musicList').innerHTML = '';
                    }
                })
                .catch(error => {
                    showStatus('搜索失败: ' + error.message, 'error');
                });
        }

        // 显示音乐列表
        function displayMusicList(music) {
            const musicList = document.getElementById('musicList');
            musicList.innerHTML = '';

            music.forEach(item => {
                const musicItem = document.createElement('div');
                musicItem.className = 'music-item';

                musicItem.innerHTML = `
                    <div class="music-title">${item.name}</div>
                    <div class="music-path">${item.path}</div>
                    <button class="play-button" onclick="playMusic('${item.path}')">播放</button>
                `;

                musicList.appendChild(musicItem);
            });
        }

        // 播放音乐
        function playMusic(path) {
            window.open(`/file?path=${encodeURIComponent(path)}`, '_blank');
        }

        // 显示状态消息
        function showStatus(message, type) {
            const statusElement = document.getElementById('statusMessage');
            statusElement.textContent = message;
            statusElement.className = `status ${type}`;

            // 3秒后清除状态消息
            setTimeout(() => {
                statusElement.textContent = '';
                statusElement.className = 'status';
            }, 3000);
        }

        // 发送语音命令
        function sendCommand() {
            const command = document.getElementById('commandInput').value;
            if (!command) {
                return;
            }

            fetch('/api/voice/command', {
                method: 'POST',
                headers: {
                    'Content-Type': 'application/json',
                },
                body: JSON.stringify({ command: command })
            })
            .then(response => response.json())
            .then(data => {
                document.getElementById('commandResponse').textContent = JSON.stringify(data, null, 2);
            })
            .catch(error => {
                document.getElementById('commandResponse').textContent = '错误: ' + error.message;
            });
        }

        // 获取硬件状态
        function getHardwareStatus() {
            fetch('/api/hardware/status')
                .then(response => response.json())
                .then(data => {
                    displayHardwareStatus(data);
                })
                .catch(error => {
                    console.error('获取硬件状态失败:', error);
                });
        }

        // 显示硬件状态
        function displayHardwareStatus(data) {
            const statusElement = document.getElementById('hardwareStatus');
            statusElement.innerHTML = '';

            Object.entries(data).forEach(([key, value]) => {
                const statusItem = document.createElement('div');
                statusItem.className = 'status-item';

                let statusClass = 'status-unknown';
                let statusText = '未知';

                if (value === true || value === 'online') {
                    statusClass = 'status-online';
                    statusText = '在线';
                } else if (value === false || value === 'offline') {
                    statusClass = 'status-offline';
                    statusText = '离线';
                }

                statusItem.innerHTML = `
                    <div>
                        <span class="status-indicator ${statusClass}"></span>
                        ${key}
                    </div>
                    <div>${statusText}</div>
                `;

                statusElement.appendChild(statusItem);
            });
        }

        // 页面加载完成后初始化
        document.addEventListener('DOMContentLoaded', () => {
            // 加载音乐列表
            fetch('/api/music/list')
                .then(response => response.json())
                .then(data => {
                    if (data.success) {
                        displayMusicList(data.results);
                        showStatus(`共加载 ${data.results.length} 首歌曲`, 'success');
                    } else {
                        showStatus('加载音乐列表失败', 'error');
                    }
                })
                .catch(error => {
                    showStatus('加载音乐列表失败: ' + error.message, 'error');
                });

            // 获取硬件状态
            getHardwareStatus();

            // 定期更新硬件状态
            setInterval(getHardwareStatus, 30000); // 每30秒更新一次

            // 搜索框回车事件
            document.getElementById('searchInput').addEventListener('keypress', (e) => {
                if (e.key === 'Enter') {
                    searchMusic();
                }
            });

            // 命令框回车事件
            document.getElementById('commandInput').addEventListener('keypress', (e) => {
                if (e.key === 'Enter') {
                    sendCommand();
                }
            });
        });
    </script>
</body>
</html>
"""

# 路由定义
@app.route('/')
def index():
    """首页"""
    return render_template_string(HTML_TEMPLATE)

@app.route('/api/music/list')
def get_music_list():
    """获取音乐列表"""
    return jsonify({
        'success': True,
        'results': music_cache,
        'total': len(music_cache)
    })

@app.route('/search')
def search_music():
    """搜索音乐"""
    query = request.args.get('name', '')
    results = search_local_music(query)

    return jsonify({
        'success': True,
        'query': query,
        'results': results,
        'total': len(results)
    })

@app.route('/file')
def get_file():
    """获取音乐文件"""
    file_path = request.args.get('path', '')

    if not file_path or not os.path.exists(file_path):
        return "文件不存在", 404

    return send_file(file_path)

@app.route('/api/voice/command', methods=['POST'])
def voice_command():
    """处理语音命令"""
    data = request.get_json()

    if not data or 'command' not in data:
        return jsonify({
            'success': False,
            'message': '无效的请求'
        }), 400

    command = data['command']
    logger.debug(f"🔍 [DEBUG] 收到原始请求: {request.data}")
    logger.debug(f"🔍 [DEBUG] 请求JSON: {data}")
    logger.debug(f"🎯 [DEBUG] 提取的命令: '{command}'")

    # 处理命令
    result = process_voice_command(command)

    return jsonify(result)

@app.route('/api/hardware/status')
def hardware_status():
    """获取硬件状态"""
    # 这里可以添加实际的硬件状态检测逻辑
    return jsonify({
        'ESP32': 'online',
        'Camera': 'online',
        'Speaker': 'online',
        'Microphone': 'online'
    })

@app.route('/modern_player')
def modern_player():
    """现代音乐播放器界面"""
    song_name = request.args.get('play', '')

    # 简单的音乐播放器HTML
    player_html = f"""
    <!DOCTYPE html>
    <html lang="zh-CN">
    <head>
        <meta charset="UTF-8">
        <meta name="viewport" content="width=device-width, initial-scale=1.0">
        <title>音乐播放器 - {song_name}</title>
        <style>
            body {{
                font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;
                margin: 0;
                padding: 0;
                background-color: #f5f5f5;
                color: #333;
                display: flex;
                flex-direction: column;
                height: 100vh;
            }}
            .header {{
                background-color: #1a1a1a;
                color: white;
                padding: 20px;
                text-align: center;
            }}
            .player {{
                flex: 1;
                display: flex;
                flex-direction: column;
                align-items: center;
                justify-content: center;
                padding: 20px;
            }}
            .song-info {{
                text-align: center;
                margin-bottom: 20px;
            }}
            .song-title {{
                font-size: 24px;
                font-weight: bold;
                margin-bottom: 10px;
            }}
            audio {{
                width: 100%;
                max-width: 600px;
                margin-top: 20px;
            }}
            .controls {{
                display: flex;
                justify-content: center;
                margin-top: 20px;
            }}
            .control-btn {{
                background-color: #3498db;
                color: white;
                border: none;
                padding: 10px 20px;
                margin: 0 10px;
                border-radius: 4px;
                cursor: pointer;
                transition: background-color 0.3s;
            }}
            .control-btn:hover {{
                background-color: #2980b9;
            }}
            .back-btn {{
                position: absolute;
                top: 20px;
                left: 20px;
                background-color: #3498db;
                color: white;
                border: none;
                padding: 10px 15px;
                border-radius: 4px;
                cursor: pointer;
                text-decoration: none;
            }}
            .back-btn:hover {{
                background-color: #2980b9;
            }}
        </style>
    </head>
    <body>
        <div class="header">
            <a href="/" class="back-btn">返回首页</a>
            <h1>🎵 音乐播放器</h1>
        </div>

        <div class="player">
            <div class="song-info">
                <div class="song-title">{song_name}</div>
            </div>

            <audio controls autoplay>
                <source src="/search?name={song_name}" type="audio/mpeg">
                您的浏览器不支持音频播放。
            </audio>

            <div class="controls">
                <button class="control-btn" onclick="document.querySelector('audio').play()">播放</button>
                <button class="control-btn" onclick="document.querySelector('audio').pause()">暂停</button>
                <button class="control-btn" onclick="document.querySelector('audio').volume = 0.5">音量 50%</button>
            </div>
        </div>
    </body>
    </html>
    """

    return player_html

# 初始化
if __name__ == '__main__':
    # 扫描音乐目录
    scan_music_directory()

    # 启动服务器
    host = '0.0.0.0'
    port = 5000

    print(f"🎵 智能音乐服务器启动 v2.0")
    print(f"✨ 支持ESP32-CAM硬件 + 语音控制")
    print(f"📡 本地地址: http://localhost:{port}")
    print(f"📡 局域网地址: http://192.168.10.103:{port}")
    print(f"🎤 语音助手: http://192.168.10.103:{port}/voice/assistant")
    print(f"🔧 硬件状态: http://192.168.10.103:{port}/api/hardware/status")
    print(f"🎵 搜索示例: http://192.168.10.103:{port}/search?name=周杰伦")
    print("按 Ctrl+C 停止")

    app.run(host=host, port=port, debug=True)
