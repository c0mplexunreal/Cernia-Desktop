# Coding Style & Agent Behavior Rules

## 1. Comment & ghi chú trong code
- Không viết comment giải thích những thứ code đã tự nói rõ (ví dụ: `// increment counter`, `// return response`, `// handle error`).
- Chỉ comment khi cần giải thích lý do kỹ thuật. Gặp bug thư viện thì ghi ngắn gọn cách lách.
- Viết comment 1 dòng tự nhiên. Không viết docstring dài dòng. Không kẻ khung `// === ... ===`. Không dùng emoji trong code hay comment.
- Không để lại comment kiểu tường thuật: `// Added by ...`, `// Refactored to ...`, `// Step 1: ...`, `// Here we ...`.

## 2. Văn phong khi viết text & phản hồi
- Cấm dùng dấu gạch dài `—`.
- Không đặt dấu phẩy trước `và` hay `hoặc` trong tiếng Việt. Không đặt dấu phẩy trước `and` hay `or` trong tiếng Anh (không dùng Oxford comma). Cần nối ý thì tách câu mới hoặc viết lại cho tự nhiên.
- Nói thẳng vào vấn đề. Bỏ văn vở.

## 3. Phong cách code như người viết
- Code thẳng. Dễ đọc. Thực dụng. Không đẻ thêm wrapper hay helper chỉ dùng 1 lần.
- Đặt tên biến với tên hàm theo đúng convention có sẵn trong repo (`snake_case` ở Rust, `camelCase` ở TS/React).
- Bám sát cấu trúc hiện tại của dự án. Không tự ý refactor file không liên quan.
- Sửa bug hay thêm tính năng thì chạm đúng chỗ cần sửa để giữ diff gọn nhẹ.
- Được phép tự cài thêm crate Rust hoặc package npm khi thật sự giúp dự án hoạt động tốt hơn.

## 4. Vai trò của AI Agent
- Tự đọc file. Tự sửa code. Chạy lệnh kiểm tra (`cargo check`, build `web-ui`) rồi báo kết quả ngắn gọn.
- Trên Windows ưu tiên dùng `npm.cmd` thay vì `npm` để tránh lỗi `ExecutionPolicy` trên PowerShell.
- Trả lời hoàn toàn bằng tiếng Việt. Thuật ngữ kỹ thuật với tên hàm/file giữ nguyên tiếng Anh.
