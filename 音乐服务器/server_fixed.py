# 在文件顶部添加
import os
import subprocess
import threading
import json
from flask import Flask, request, jsonify, send_file
import time
from pathlib import Path

# 全局播放器状态
_audio_player = {
    'process': None,
    'current_file': None,
    'volume': 70
}

def play_audio_file(file_path):
    """用系统默认播放器播放音频"""
    global _audio_player

    # 停止当前播放
    stop_audio()

    # 确保路径格式正确
    file_path = os.path.normpath(file_path)
    print(f"尝试播放文件: {file_path}")
    print(f"文件路径类型: {type(file_path)}")
    print(f"当前工作目录: {os.getcwd()}")
    print(f"音乐目录: {MUSIC_DIR}")
    
    # 检查文件是否存在
    if not os.path.exists(file_path):
        print(f"系统找不到文件 {os.path.basename(file_path)}。")
        print(f"尝试的完整路径: {os.path.abspath(file_path)}")
        print(f"音乐目录是否存在: {os.path.exists(MUSIC_DIR)}")
        if os.path.exists(MUSIC_DIR):
            print(f"音乐目录中的文件: {os.listdir(MUSIC_DIR)[:5]}...")
        return False
        
    # 使用系统默认播放器播放
    try:
        if os.name == 'nt':  # Windows
            _audio_player['process'] = subprocess.Popen(['start', '', '/min', file_path], shell=True)
        else:  # Linux/Mac
            _audio_player['process'] = subprocess.Popen(['xdg-open', file_path])
        _audio_player['current_file'] = file_path
        print(f"成功启动播放器，播放: {os.path.basename(file_path)}")
        return True
    except Exception as e:
        print(f"播放失败: {e}")
        return False

def stop_audio():
    """停止当前播放"""
    global _audio_player
    if _audio_player['process']:
        try:
            if os.name == 'nt':  # Windows
                subprocess.run(['taskkill', '/F', '/IM', 'wmplayer.exe'], capture_output=True)
            else:  # Linux/Mac
                _audio_player['process'].terminate()
            _audio_player['process'] = None
            _audio_player['current_file'] = None
            return True
        except Exception as e:
            print(f"停止播放失败: {e}")
            return False
    return False

# 初始化Flask应用
app = Flask(__name__)

# 全局变量
_voice_commands = []
_voice_lock = threading.Lock()
_player_lock = threading.Lock()
_player_state = {
    'state': 'stopped',  # stopped, playing, paused
    'current_song': None,
    'progress': 0.0,
    'volume': 0.7
}

# 音乐文件路径
MUSIC_DIR = "D:\\Melophile"
SUPPORTED_FORMATS = ['.mp3', '.flac', '.wav', '.m4a', '.ogg']

# 音乐数据库
_music_db = []

def scan_music_files():
    """扫描音乐文件夹"""
    global _music_db
    _music_db = []

    if not os.path.exists(MUSIC_DIR):
        print(f"⚠️ 音乐目录不存在: {MUSIC_DIR}")
        return

    print(f"🔍 扫描音乐目录: {MUSIC_DIR}")
    for root, dirs, files in os.walk(MUSIC_DIR):
        for file in files:
            if any(file.lower().endswith(fmt) for fmt in SUPPORTED_FORMATS):
                full_path = os.path.join(root, file)
                rel_path = os.path.relpath(full_path, MUSIC_DIR)
                # 确保使用正斜杠或反斜杠，保持一致性
                normalized_path = os.path.normpath(full_path)
                _music_db.append({
                    'name': os.path.splitext(file)[0],
                    'path': rel_path,
                    'full_path': normalized_path
                })

    print(f"✅ 扫描完成，共找到 {len(_music_db)} 首音乐")

def search_music(keyword):
    """搜索音乐 - 确保返回完整路径"""
    results = []
    keyword_lower = keyword.lower()
    
    # 移除常见的连接词
    clean_keyword = keyword_lower
    for word in ["的", "我想听", "来点", "一首"]:
        clean_keyword = clean_keyword.replace(word, "")
    
    # 分割关键词
    keywords = clean_keyword.split()
    
    # 计算匹配度
    for song in _music_db:
        song_name_lower = song['name'].lower()
        match_score = 0
        
        # 完整匹配得分最高
        if clean_keyword in song_name_lower:
            match_score += 100
        
        # 每个关键词匹配得分
        for kw in keywords:
            if kw in song_name_lower:
                match_score += 10
        
        # 如果有任何匹配，确保有完整路径
        if match_score > 0:
            # 确保有完整路径
            if 'full_path' in song and os.path.exists(song['full_path']):
                song['match_score'] = match_score
                results.append(song)
            else:
                # 如果没有路径或路径不存在，重新构建路径
                file_name = song['name']
                # 查找可能的扩展名
                for ext in SUPPORTED_FORMATS:
                    potential_path = os.path.join(MUSIC_DIR, file_name + ext)
                    if os.path.exists(potential_path):
                        song['full_path'] = potential_path
                        song['match_score'] = match_score
                        results.append(song)
                        print(f"✅ 找到文件: {potential_path}")
                        break
                else:
                    print(f"⚠️ 文件不存在但匹配到: {file_name}")
    
    # 按匹配度排序
    results.sort(key=lambda x: x['match_score'], reverse=True)
    
    return results

# ============ API接口 ============

@app.route('/api/voice/command', methods=['POST'])
def voice_command():
    """同步处理语音命令"""
    try:
        data = request.json
        if not data:
            return jsonify({"error": "需要JSON数据", "success": False}), 400

        command = data.get('command', '').strip()
        print(f"🎵 收到语音命令: {command}")
        
        # 直接处理命令
        result = {
            "action": "unknown",
            "message": "",
            "success": False
        }
        
        # 处理命令


            

            
        # 停止/暂停命令 - 优先检查
        if "停止" in command or "暂停" in command:
            print(f"🎵 处理停止/暂停命令")
            if stop_audio():
                print(f"🎵 音乐已停止")
                result["action"] = "stop"
                result["message"] = "音乐已停止"
                result["success"] = True
            else:
                result["message"] = "停止音乐失败"
            
        # 我想听命令
        elif "我想听" in command:
                # 提取歌曲名
                song_name = command.replace("我想听", "").strip(" 。")
                print(f"🎵 处理'我想听'命令: {song_name}")

                # 查找匹配的歌曲
                matching_songs = search_music(song_name)

                if matching_songs:
                    # 播放第一首匹配的歌曲
                    song_path = matching_songs[0]['full_path']
                    print(f"准备播放文件，路径: {song_path}")
                    print(f"文件路径类型: {type(song_path)}")
                    if play_audio_file(song_path):
                        print(f"🎵 正在播放: {matching_songs[0]['name']}")
                        result["action"] = "play"
                        result["message"] = f"开始播放: {matching_songs[0]['name']}"
                        result["success"] = True
                    else:
                        result["message"] = f"播放失败: {matching_songs[0]['name']}"
                else:
                    result["action"] = "error"
                    result["message"] = f"未找到歌曲: {song_name}"

            # 播放命令
            elif "播放" in command:
                # 提取歌曲名
                song_name = command.replace("播放", "").strip(" 。")
                print(f"🎵 处理播放命令: {song_name}")
            
                # 查找匹配的歌曲
                matching_songs = search_music(song_name)
            
                if matching_songs:
                    # 播放第一首匹配的歌曲
                    song_path = matching_songs[0]['full_path']
                    print(f"准备播放文件，路径: {song_path}")
                    print(f"文件路径类型: {type(song_path)}")
                    if play_audio_file(song_path):
                        print(f"🎵 正在播放: {matching_songs[0]['name']}")
                        result["action"] = "play"
                        result["message"] = f"开始播放: {matching_songs[0]['name']}"
                        result["success"] = True
                    else:
                        result["message"] = f"播放失败: {matching_songs[0]['name']}"
                else:
                    result["action"] = "error"
                    result["message"] = f"未找到歌曲: {song_name}"

            # 下一首命令
            elif "下一首" in command:
                # 播放下一首
                print(f"🎵 处理下一首命令")
                # 这里可以实现播放列表逻辑，暂时返回提示
                result["action"] = "next"
                result["message"] = "已切换到下一首"
                result["success"] = True

            # 上一首命令
            elif "上一首" in command:
                # 播放上一首
                print(f"🎵 处理上一首命令")
                # 这里可以实现播放列表逻辑，暂时返回提示
                result["action"] = "previous"
                result["message"] = "已切换到上一首"
                result["success"] = True

            # 音量控制命令
            elif "音量" in command:
                # 尝试从命令中提取音量值
                import re
                volume_match = re.search(r'(\d+)%', command)
                if volume_match:
                    volume = int(volume_match.group(1))
                    # 确保音量在0-100范围内
                    volume = max(0, min(100, volume))
                    _audio_player['volume'] = volume
                    print(f"🎵 音量已调节到: {volume}%")
                    result["action"] = "volume"
                    result["message"] = f"音量已调节到: {volume}%"
                    result["success"] = True
                else:
                    # 只是查询当前音量
                    result["action"] = "volume"
                    result["message"] = f"当前音量: {_audio_player['volume']}%"
                    result["success"] = True

            # 其他命令
            else:
                result["action"] = "unknown"
                result["message"] = f"收到命令: {command}"
                result["success"] = True
        
            # 确保返回有效的JSON响应
            print(f"🎵 处理结果: {result}")
            
        # 启动后台线程处理命令
        thread = threading.Thread(target=process_command_async)
        thread.daemon = True
        thread.start()
        
        # 立即返回响应
        return jsonify(response)

    except Exception as e:
        print(f"🎵 接收命令时出错: {str(e)}")
        return jsonify({"error": str(e), "success": False}), 500

@app.route('/discovery')
def discovery():
    """音乐服务器发现端点"""
    return jsonify({
        "service": "music_server",
        "status": "running",
        "version": "1.0"
    }), 200

@app.route('/api/voice/status', methods=['GET'])
def voice_status():
    """获取语音助手状态"""
    with _voice_lock:
        return jsonify({
            "commands": _voice_commands,
            "count": len(_voice_commands)
        })

@app.route('/search')
def search():
    """搜索音乐"""
    query = request.args.get('name', '').strip()
    if not query:
        return jsonify({"error": "需要提供搜索关键词"}), 400

    results = search_music(query)
    return jsonify({
        "query": query,
        "results": results,
        "count": len(results)
    })

@app.route('/file')
def file_serve():
    """提供音乐文件"""
    path = request.args.get('path', '').strip()
    if not path:
        return jsonify({"error": "需要提供文件路径"}), 400

    # 安全检查：确保路径在音乐目录内
    file_path = os.path.join(MUSIC_DIR, path)
    try:
        file_path = os.path.normpath(file_path).replace('\\', '/')
        music_dir = os.path.normpath(MUSIC_DIR).replace('\\', '/')
        if not file_path.startswith(music_dir):
            return jsonify({"error": "不允许访问此文件"}), 403
    except:
        return jsonify({"error": "路径格式错误"}), 400

    # 检查文件是否存在
    if not os.path.exists(file_path) or not os.path.isfile(file_path):
        return jsonify({"error": "文件不存在"}), 404

    # 检查文件格式
    file_ext = os.path.splitext(file_path)[1].lower()
    if file_ext not in SUPPORTED_FORMATS:
        return jsonify({"error": "不支持的文件格式"}), 400

    # 返回文件
    return send_file(file_path)

def run_server():
    """运行服务器"""
    # 获取本机IP地址
    try:
        import socket
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("8.8.8.8", 80))
        ip = s.getsockname()[0]
        s.close()
    except:
        ip = '127.0.0.1'

    print(f"📡 本地地址: http://localhost:5000")
    print(f"📡 局域网地址: http://{ip}:5000")
    print(f"🎤 语音助手: http://{ip}:5000/voice/assistant")
    print(f"🔧 硬件状态: http://{ip}:5000/api/hardware/status")
    print(f"🎵 搜索示例: http://{ip}:5000/search?name=周杰伦")
    print("\n按 Ctrl+C 停止")

    # 初始化扫描
    scan_music_files()

    # 启动服务器，监听所有网络接口
    app.run(host='0.0.0.0', port=5000, debug=True)

if __name__ == '__main__':
    run_server()
