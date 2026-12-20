# UML class diagram

GitHub renders this Mermaid diagram automatically.

```mermaid
classDiagram
    direction LR

    class TaskConfig {
        +string name
        +long period_us
        +long deadline_us
        +int priority
        +int iterations
    }
    class PeriodicTask {
        -TaskConfig cfg_
        -Job job_
        -LatencyStats stats_
        -pthread_t thread_
        -bool realtime_
        +start()
        +join()
        +stats() LatencyStats
        +realtime() bool
        -run()
    }
    class LatencyStats {
        -vector~double~ samples_
        -size_t misses_
        +record(latency_us, missed)
        +min() double
        +avg() double
        +max() double
        +percentile(p) double
        +jitter() double
    }
    PeriodicTask *-- TaskConfig
    PeriodicTask *-- LatencyStats

    class FrameHeader {
        +uint16 magic
        +uint8 version
        +FrameType type
        +uint32 sequence
        +uint64 timestamp_us
        +uint16 payload_len
    }
    class SensorReading {
        +uint16 sensor_id
        +int32 value_milli
        +uint8 status
    }
    class Socket {
        -int fd_
        +write_all(bytes) bool
        +read_exact(buf, n) bool
        +read_frame() optional
    }
    class TcpServer {
        -Socket listen_sock_
        +port() uint16
        +accept_client() Socket
    }
    class TcpClient {
        +connect_to(host, port)$ Socket
    }
    TcpServer *-- Socket
    TcpServer ..> Socket : creates
    TcpClient ..> Socket : creates
    Socket ..> FrameHeader : reads/writes
    FrameHeader .. SensorReading : payload

    class Pipe {
        -int fds_[2]
        +use_as_reader()
        +use_as_writer()
        +write_sample(IpcSample) bool
        +read_sample() optional
    }
    class IpcSample {
        +uint32 sequence
        +int32 value_milli
        +int64 sent_ns
    }
    Pipe ..> IpcSample

    class TopicBus {
        +topic~T~(name, qos) Topic
        +create_publisher~T~(name, qos) Publisher
        +create_subscriber~T~(name, qos, cb) Subscriber
    }
    class Topic~T~ {
        -string name_
        -QoS qos_
        -deque~T~ last_
        +publish(T)
        +subscribe(qos, cb) Subscriber
    }
    class Publisher~T~ {
        +write(T)
    }
    class Subscriber~T~ {
        -QoS qos_
        -deque~T~ history_
        +deliver(T)
        +take() optional~T~
        +pending() size_t
    }
    class QoS {
        +size_t history_depth
    }
    TopicBus o-- Topic~T~
    Topic~T~ o-- Subscriber~T~
    Publisher~T~ --> Topic~T~
    Topic~T~ *-- QoS
    Subscriber~T~ *-- QoS
```

How to read the arrows: `*--` means the class owns the other one (composition), `o--` means it holds references to the other (aggregation), `-->` means it points to it, and `..>` means it uses or creates it.
