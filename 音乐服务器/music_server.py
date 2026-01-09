# Music Server - Fixed Version
import os
import sys
import json
import re
import difflib
import logging
import subprocess
import tempfile
from pathlib import Path
from flask import Flask, request, jsonify, send_file, render_template_string, Response

# 设置控制台输出编码为UTF-8，以支持emoji表情
if sys.platform == 'win32':
    import codecs
    sys.stdout = codecs.getwriter('utf-8')(sys.stdout.buffer, 'strict')
    sys.stderr = codecs.getwriter('utf-8')(sys.stderr.buffer, 'strict')

# Configure logging
logging.basicConfig(level=logging.DEBUG, format='%(asctime)s - %(levelname)s - %(message)s')
logger = logging.getLogger(__name__)

# 创建文件处理器，记录到文件
file_handler = logging.FileHandler('music_server_debug.log', encoding='utf-8')
file_handler.setLevel(logging.DEBUG)
file_formatter = logging.Formatter('%(asctime)s - %(name)s - %(levelname)s - %(message)s')
file_handler.setFormatter(file_formatter)
logger.addHandler(file_handler)

# Create Flask app
app = Flask(__name__)

# 确保Flask不返回额外输出
app.config.update(
    JSON_SORT_KEYS=False,
    JSONIFY_PRETTYPRINT_REGULAR=False,
    LOGGER_NAME='music_server',
    LOGGER_HANDLER_POLICY='always',
    LOG_LEVEL='INFO'
)

# 添加请求后处理器，记录API请求
@app.after_request
def log_response(response):
    if '/api/' in request.path:
        app.logger.info(f"API请求: {request.method} {request.path} - 状态码: {response.status_code}")
    return response

# Music directory
MUSIC_DIR = "D:/Melophile"
music_cache = []
opus_cache = {}  # opus文件缓存: {原文件路径: opus文件路径}

def get_audio_info(audio_path):
    """获取音频文件的详细信息，包括采样率、声道数等"""
    ffmpeg_path = r"D:\ffmpeg\bin\ffmpeg.exe"

    cmd = [
        ffmpeg_path,
        '-i', audio_path,
        '-f', 'null',
        '-'
    ]

    result = subprocess.run(cmd, capture_output=True, text=True)

    # 从ffmpeg输出中解析音频信息
    info = {
        'sample_rate': None,
        'channels': None,
        'duration': None
    }

    # 解析采样率
    sample_rate_match = re.search(r'Stream #\d+:\d+.*?(\d+) Hz', result.stderr)
    if sample_rate_match:
        info['sample_rate'] = int(sample_rate_match.group(1))

    # 解析声道数
    channels_match = re.search(r'Stream #\d+:\d+.*?(\d+) channels?', result.stderr)
    if channels_match:
        info['channels'] = int(channels_match.group(1))

    # 解析时长
    duration_match = re.search(r'Duration: (\d+):(\d+):(\d+\.\d+)', result.stderr)
    if duration_match:
        hours = int(duration_match.group(1))
        minutes = int(duration_match.group(2))
        seconds = float(duration_match.group(3))
        info['duration'] = hours * 3600 + minutes * 60 + seconds

    return info

def convert_to_pcm(audio_path, target_sample_rate=16000):
    """将音频转换为PCM格式，避免客户端二次解码

    Args:
        audio_path: 源音频文件路径
        target_sample_rate: 目标采样率，默认16000Hz（匹配小智硬件）

    Returns:
        pcm文件路径
    """
    ffmpeg_path = r"D:\ffmpeg\bin\ffmpeg.exe"

    import subprocess
    import os
    import hashlib

    # 生成缓存文件名（包含采样率信息）
    file_hash = hashlib.md5(f"{audio_path}_{target_sample_rate}".encode()).hexdigest()[:8]
    pcm_file = f"pcm_cache/{file_hash}_{target_sample_rate}.pcm"
    os.makedirs("pcm_cache", exist_ok=True)

    # 如果已存在，直接返回
    if os.path.exists(pcm_file):
        return pcm_file

    # 转码命令：转换为PCM格式
    cmd = [
        ffmpeg_path,
        '-i', audio_path,
        '-f', 's16le',  # 16位小端PCM
        '-acodec', 'pcm_s16le',
        '-ac', '1',  # 单声道
        '-ar', str(target_sample_rate),
        '-y',
        pcm_file
    ]

    # 执行转码
    result = subprocess.run(cmd, capture_output=True, text=True)

    if result.returncode == 0 and os.path.exists(pcm_file):
        return pcm_file
    else:
        # 转码失败，返回None
        return None

def convert_to_opus(audio_path):
    ffmpeg_path = r"D:\ffmpeg\bin\ffmpeg.exe"

    import subprocess
    import os
    import hashlib

    # 生成缓存文件名
    file_hash = hashlib.md5(audio_path.encode()).hexdigest()[:8]
    opus_file = f"opus_cache/{file_hash}.opus"
    os.makedirs("opus_cache", exist_ok=True)

    # 如果已存在，直接返回
    if os.path.exists(opus_file):
        return opus_file

    # 转码命令
    cmd = [
        ffmpeg_path,
        '-i', audio_path,
        '-c:a', 'libopus',
        '-b:a', '64k',
        '-ac', '1',
        '-ar', '16000',
        '-y',
        opus_file
    ]

    # 执行转码
    result = subprocess.run(cmd, capture_output=True, text=True)

    if result.returncode == 0 and os.path.exists(opus_file):
        return opus_file
    else:
        # 转码失败，返回原始文件
        return audio_path

def clean_song_name(song_name):
    """Clean song name, remove punctuation and spaces"""
    # Remove punctuation
    cleaned = re.sub(r'[。，.,!！?？\s-]', '', song_name)
    return cleaned.lower()

def fuzzy_match(query, song_name):
    """Fuzzy matching algorithm"""
    # Clean query and song name
    query_clean = clean_song_name(query)
    song_clean = clean_song_name(song_name)

    # Use similarity matching
    similarity = difflib.SequenceMatcher(None, query_clean, song_clean).ratio()

    return similarity > 0.6  # Consider it a match if 60% similar

def search_local_music(query):
    """Search local music"""
    if not query:
        return []

    # Clean query string, remove punctuation
    query_clean = re.sub(r'[。，.,!！?？]', '', query).strip()

    matches = []

    for song in music_cache:
        song_name = song['name']

        # 1. Exact match (without artist)
        if query_clean.lower() in song_name.lower():
            matches.append(song)
            continue

        # 2. Partial match (only match song name part, ignore artist)
        if ' - ' in song_name:
            song_part = song_name.split(' - ')[1]
            if query_clean.lower() in song_part.lower():
                matches.append(song)
                continue

        # 3. Match after removing bracket content
        if '(' in song_name:
            song_no_brackets = re.sub(r'\([^)]*\)', '', song_name)
            if query_clean.lower() in song_no_brackets.lower():
                matches.append(song)
                continue

        # 4. Fuzzy match
        if fuzzy_match(query_clean, song_name):
            matches.append(song)

    # 记录搜索结果
    if matches:
        logger.info(f"找到 {len(matches)} 首匹配的歌曲")
    else:
        logger.warning(f"未找到匹配的歌曲: {query_clean}")

    return matches

def scan_music_directory():
    """Scan music directory"""
    global music_cache
    music_cache = []

    if not os.path.exists(MUSIC_DIR):
        logger.error(f"Music directory does not exist: {MUSIC_DIR}")
        return

    logger.info(f"扫描音乐目录: {MUSIC_DIR}")

    # Supported music file formats
    supported_formats = ['.mp3', '.flac', '.wav', '.m4a', '.ogg']

    # Scan directory
    for root, _, files in os.walk(MUSIC_DIR):
        for file in files:
            file_path = os.path.join(root, file)
            file_ext = os.path.splitext(file)[1].lower()

            if file_ext in supported_formats:
                # Extract filename (without extension)
                file_name = os.path.splitext(file)[0]

                # Add to music cache
                music_cache.append({
                    'name': file_name,
                    'path': file_path,
                    'size': os.path.getsize(file_path)
                })

    logger.info(f"扫描完成，共 {len(music_cache)} 首歌曲")

def process_voice_command(command):
    """Process voice command"""
    if not command:
        return {'success': False, 'message': 'Empty command'}

    # Convert to lowercase for processing
    command_lower = command.lower()

    # Check if it contains a play command
    is_play_command = '播放' in command_lower

    # Split command, extract song name
    if is_play_command:
        # Use regex to split, more precise
        parts = re.split(r'播放', command, 1)
        if len(parts) > 1:
            song_name = parts[1].strip()
            # Remove punctuation
            song_name = re.sub(r'[。，.,!！?？]', '', song_name).strip()
            logger.info(f"搜索歌曲: {song_name}")

            # Search music
            search_results = search_local_music(song_name)
            
            # 简化搜索过程，不记录每首歌的匹配情况
            for song in music_cache:
                # Check if it matches
                if song_name.lower() in song['name'].lower():
                    search_results.append(song)
                elif ' - ' in song['name']:
                    song_part = song['name'].split(' - ')[1]
                    if song_name.lower() in song_part.lower():
                        search_results.append(song)

            if search_results:
                # Select best match
                best_match = search_results[0]

                # Generate play URL
                # 先处理路径，再在f-string中使用
                encoded_path = best_match['path'].replace('\\', '%5C').replace(':', '%3A').replace(' ', '%20')
                play_url = f"http://192.168.10.103:5000/file?path={encoded_path}"
                web_player_url = f"http://192.168.10.103:5000/modern_player?play={best_match['name'].replace(' ', '%20')}"

                # Return success response
                result = {
                    'action': 'play',
                    'message': f"Starting to play: {best_match['name']}",
                    'song': best_match['name'],
                    'direct_url': play_url,
                    'web_player_url': web_player_url,
                    'success': True
                }

                logger.info(f"播放歌曲: {best_match['name']}")
                return result
            else:
                # No matching song found
                result = {
                    'action': 'search',
                    'message': f"Song not found: {song_name}.",
                    'suggestion': "Try saying: Play Ban Shan Ting Yu",
                    'success': True
                }

                logger.debug(f"❌ [DEBUG] Song not found, preparing to return response: {result}")
                return result

    # If not a play command or no song found, return default response
    return {
        'action': 'unknown',
        'message': 'Unrecognized command',
        'success': False
    }

# HTML Template
HTML_TEMPLATE = """
<!DOCTYPE html>
<html lang="zh-CN">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Smart Music Server</title>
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
        <h1>🎵 Smart Music Server</h1>

        <div class="search-box">
            <input type="text" id="searchInput" placeholder="Search songs...">
            <button onclick="searchMusic()">Search</button>
        </div>

        <div id="statusMessage" class="status"></div>

        <div id="musicList" class="music-list"></div>

        <div class="voice-assistant">
            <h2>🎤 Voice Assistant Test</h2>
            <div class="command-box">
                <input type="text" id="commandInput" placeholder="Enter voice command, e.g.: Play Ban Shan Ting Yu">
                <button onclick="sendCommand()">Send Command</button>
                <div id="commandResponse" class="response"></div>
            </div>
        </div>

        <div class="hardware-status">
            <h2>🔧 Hardware Status</h2>
            <div id="hardwareStatus"></div>
        </div>

        <div class="version-info">
            Smart Music Server v2.0 - Supports ESP32-CAM Hardware + Voice Control
        </div>
    </div>

    <script>
        // Search music
        function searchMusic() {
            const query = document.getElementById('searchInput').value;
            if (!query) {
                showStatus('Please enter search keywords', 'error');
                return;
            }

            fetch(`/search?name=${encodeURIComponent(query)}`)
                .then(response => response.json())
                .then(data => {
                    if (data.success && data.results.length > 0) {
                        displayMusicList(data.results);
                        showStatus(`Found ${data.results.length} songs`, 'success');
                    } else {
                        showStatus('No matching songs found', 'error');
                        document.getElementById('musicList').innerHTML = '';
                    }
                })
                .catch(error => {
                    showStatus('Search failed: ' + error.message, 'error');
                });
        }

        // Display music list
        function displayMusicList(music) {
            const musicList = document.getElementById('musicList');
            musicList.innerHTML = '';

            music.forEach(item => {
                const musicItem = document.createElement('div');
                musicItem.className = 'music-item';

                musicItem.innerHTML = `
                    <div class="music-title">${item.name}</div>
                    <div class="music-path">${item.path}</div>
                    <button class="play-button" onclick="playMusic('${item.path}')">Play</button>
                `;

                musicList.appendChild(musicItem);
            });
        }

        // Play music
        function playMusic(path) {
            window.open(`/file?path=${encodeURIComponent(path)}`, '_blank');
        }

        // Show status message
        function showStatus(message, type) {
            const statusElement = document.getElementById('statusMessage');
            statusElement.textContent = message;
            statusElement.className = `status ${type}`;

            // Clear status message after 3 seconds
            setTimeout(() => {
                statusElement.textContent = '';
                statusElement.className = 'status';
            }, 3000);
        }

        // Send voice command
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
                document.getElementById('commandResponse').textContent = 'Error: ' + error.message;
            });
        }

        // Get hardware status
        function getHardwareStatus() {
            fetch('/api/hardware/status')
                .then(response => response.json())
                .then(data => {
                    displayHardwareStatus(data);
                })
                .catch(error => {
                    console.error('Failed to get hardware status:', error);
                });
        }

        // Display hardware status
        function displayHardwareStatus(data) {
            const statusElement = document.getElementById('hardwareStatus');
            statusElement.innerHTML = '';

            Object.entries(data).forEach(([key, value]) => {
                const statusItem = document.createElement('div');
                statusItem.className = 'status-item';

                let statusClass = 'status-unknown';
                let statusText = 'Unknown';

                if (value === true || value === 'online') {
                    statusClass = 'status-online';
                    statusText = 'Online';
                } else if (value === false || value === 'offline') {
                    statusClass = 'status-offline';
                    statusText = 'Offline';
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

        // Initialize after page load
        document.addEventListener('DOMContentLoaded', () => {
            // Load music list
            fetch('/api/music/list')
                .then(response => response.json())
                .then(data => {
                    if (data.success) {
                        displayMusicList(data.results);
                        showStatus(`Loaded ${data.results.length} songs`, 'success');
                    } else {
                        showStatus('Failed to load music list', 'error');
                    }
                })
                .catch(error => {
                    showStatus('Failed to load music list: ' + error.message, 'error');
                });

            // Get hardware status
            getHardwareStatus();

            // Update hardware status periodically
            setInterval(getHardwareStatus, 30000); // Update every 30 seconds

            // Search box enter event
            document.getElementById('searchInput').addEventListener('keypress', (e) => {
                if (e.key === 'Enter') {
                    searchMusic();
                }
            });

            // Command box enter event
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

# Route definitions
@app.route('/')
def index():
    """Home page"""
    return render_template_string(HTML_TEMPLATE)

@app.route('/api/music/list')
def get_music_list():
    """Get music list"""
    return jsonify({
        'success': True,
        'results': music_cache,
        'total': len(music_cache)
    })

@app.route('/search')
def search_music():
    """Search music"""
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
    """Get music file - 支持流式传输PCM数据"""
    file_path = request.args.get('path', '')

    if not file_path or not os.path.exists(file_path):
        return "File does not exist", 404

    # 检查是否是PCM文件
    if file_path.endswith('.pcm'):
        # 流式传输PCM数据
        def generate():
            with open(file_path, 'rb') as f:
                while True:
                    data = f.read(4096)  # 每次读取4KB
                    if not data:
                        break
                    yield data

        response = Response(
            generate(),
            mimetype='application/octet-stream',
            headers={
                'Content-Disposition': f'attachment; filename={os.path.basename(file_path)}',
                'Content-Type': 'audio/pcm',
                'X-Sample-Rate': '16000',
                'X-Channels': '1',
                'X-Bits-Per-Sample': '16'
            }
        )
        return response
    else:
        # 非PCM文件，使用send_file
        return send_file(file_path)

@app.route('/api/voice/command', methods=['POST'])
def voice_command():
    """Process voice command"""
    data = request.get_json()

    if not data or 'command' not in data:
        return jsonify({
            'success': False,
            'message': 'Invalid request'
        }), 400

    command = data['command']

    # Process command
    result = process_voice_command(command)
    
    # 只记录关键信息
    if result.get("success", False):
        logger.info(f"🎵 {result.get('message', '')}")
    else:
        logger.warning(f"❌ 处理失败: {result.get('message', '')}")
    
    # 确保返回纯JSON，无额外输出
    return jsonify(result)

@app.route('/api/hardware/status')
def hardware_status():
    """Get hardware status"""
    # You can add actual hardware status detection logic here
    return jsonify({
        'ESP32': 'online',
        'Camera': 'online',
        'Speaker': 'online',
        'Microphone': 'online'
    })

@app.route('/api/music/play_clean', methods=['POST'])
def play_music_clean():
    """Clean music play endpoint for embedded devices"""
    data = request.get_json()

    if not data or 'command' not in data:
        return jsonify({
            'success': False,
            'message': 'Invalid request'
        }), 400

    command = data['command']

    # 只处理播放命令
    if '播放' not in command.lower():
        return jsonify({
            'success': False,
            'message': 'Not a play command'
        })

    # 提取歌曲名
    parts = re.split(r'播放', command, 1)
    if len(parts) <= 1:
        return jsonify({
            'success': False,
            'message': 'No song name specified'
        })

    song_name = parts[1].strip()
    # 移除标点符号
    song_name = re.sub(r'[。，.,!！?？]', '', song_name).strip()

    # 搜索音乐
    search_results = search_local_music(song_name)

    if search_results:
        # 选择最佳匹配
        best_match = search_results[0]

        # 转换为PCM格式（16000Hz，单声道，避免客户端二次解码）
        pcm_file = convert_to_pcm(best_match['path'], target_sample_rate=16000)
        if not pcm_file:
            return jsonify({
                'success': False,
                'message': 'Failed to convert audio to PCM format'
            })

        # 生成PCM播放URL
        encoded_path = pcm_file.replace('\\', '%5C').replace(':', '%3A').replace(' ', '%20')
        pcm_url = f"http://192.168.10.103:5000/file?path={encoded_path}"

        # 返回完整的播放信息
        web_player_url = f"http://192.168.10.103:5000/modern_player?play={best_match['name'].replace(' ', '%20')}"

        return jsonify({
            'success': True,
            'action': 'play',
            'message': f"Starting to play: {best_match['name']}",
            'song': best_match['name'],
            'file_url': pcm_url,
            'direct_url': pcm_url,
            'web_player_url': web_player_url,
            'sample_rate': 16000,  # 明确告知客户端采样率
            'format': 'pcm'  # 明确告知客户端格式
        })
    else:
        # 没有找到匹配的歌曲
        return jsonify({
            'success': False,
            'message': f'Song not found: {song_name}'
        })

@app.route('/modern_player')
def modern_player():
    """Modern music player interface"""
    song_name = request.args.get('play', '')

    # Simple music player HTML
    player_html = f"""
    <!DOCTYPE html>
    <html lang="zh-CN">
    <head>
        <meta charset="UTF-8">
        <meta name="viewport" content="width=device-width, initial-scale=1.0">
        <title>Music Player - {song_name}</title>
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
            <a href="/" class="back-btn">Back to Home</a>
            <h1>🎵 Music Player</h1>
        </div>

        <div class="player">
            <div class="song-info">
                <div class="song-title">{song_name}</div>
            </div>

            <audio controls autoplay>
                <source src="/search?name={song_name}" type="audio/mpeg">
                Your browser does not support audio playback.
            </audio>

            <div class="controls">
                <button class="control-btn" onclick="document.querySelector('audio').play()">Play</button>
                <button class="control-btn" onclick="document.querySelector('audio').pause()">Pause</button>
                <button class="control-btn" onclick="document.querySelector('audio').volume = 0.5">Volume 50%</button>
            </div>
        </div>
    </body>
    </html>
    """

    return player_html

# Initialization
if __name__ == '__main__':
    # Scan music directory
    scan_music_directory()

    # Start server
    host = '0.0.0.0'
    port = 5000

    print(f"音乐服务器启动中...")
    print(f"本地地址: http://localhost:{port}")
    print(f"局域网地址: http://192.168.10.103:{port}")
    print("按 Ctrl+C 停止服务器")

    # 在生产模式下运行，不输出调试信息
    app.run(host=host, port=port, debug=False)
