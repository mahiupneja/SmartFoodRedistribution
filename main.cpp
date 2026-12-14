#define NOMINMAX
#include <iostream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <memory>
#include <sstream>
#include <iomanip>
#include <cassert>
#include <vector>
#include <queue>
#include <functional>
#include <limits>
#include <cmath>
#include <algorithm>
#include <mutex>


#include "httplib.h"
#include "json.hpp"

using namespace std;
using json = nlohmann::json;


std::mutex g_appMutex;

const double MIN_FOOD_QTY = 2.0;
const double VOLUNTEER_SPEED = 20.0;





enum class DonationStatus
{
    AVAILABLE,
    WAITING,
    PARTIALLY_ALLOCATED,
    FULLY_ALLOCATED,
    EXPIRED
};


enum class DeliveryStatus
{
    ASSIGNED,
    PICKED_UP,
    DELIVERED
};

enum class NeedPriority
{
    NORMAL = 1,
    HIGH = 2,
    EMERGENCY = 3
};





struct Donor
{
    string donorID;
    string name;
    string phone;
    string locationId;
};





class Receiver
{
public:
    string receiverID;
    string name;
    string phone;
    string locationId;

    string foodType;

    double requiredQty;
    double remainingNeedQty;

    NeedPriority needPriority;

    Receiver(string id, string n, string p,
             string loc, string food,
             double qty, NeedPriority priority)
    {
        receiverID = id;
        name = n;
        phone = p;
        locationId = loc;
        foodType = food;

        requiredQty = qty;
        remainingNeedQty = qty;

        needPriority = priority;
    }

    virtual string getReceiverType() const = 0;

    virtual bool canAccept(
        const string &food,
        double quantity,
        bool readyToEat) const = 0;

    virtual ~Receiver() {}
};





class NGO : public Receiver
{
public:
    NGO(string id, string n, string p,
        string loc, string food,
        double qty, NeedPriority priority)
        : Receiver(id, n, p, loc, food, qty, priority)
    {
    }

    string getReceiverType() const override
    {
        return "NGO";
    }

    bool canAccept(
        const string &food,
        double quantity,
        bool readyToEat) const override
    {
        return food == foodType &&
               quantity > 0 &&
               remainingNeedQty > 0;
    }
};





class CommunityKitchen : public Receiver
{
public:
    CommunityKitchen(string id, string n, string p,
                     string loc, string food,
                     double qty, NeedPriority priority)
        : Receiver(id, n, p, loc, food, qty, priority)
    {
    }

    string getReceiverType() const override
    {
        return "Community Kitchen";
    }

    bool canAccept(
        const string &food,
        double quantity,
        bool readyToEat) const override
    {
        return food == foodType &&
               quantity > 0 &&
               remainingNeedQty > 0;
    }
};





class StreetSpot : public Receiver
{
public:
    StreetSpot(string id, string n, string p,
               string loc, string food,
               double qty, NeedPriority priority)
        : Receiver(id, n, p, loc, food, qty, priority)
    {
    }

    string getReceiverType() const override
    {
        return "Street Spot";
    }

    bool canAccept(
        const string &food,
        double quantity,
        bool readyToEat) const override
    {
        return food == foodType &&
               quantity > 0 &&
               remainingNeedQty > 0 &&
               readyToEat;
    }
};





struct Volunteer
{
    string volunteerID;
    string name;
    string phone;

    string currentLocation;

    int freeAt;
};





struct FoodDonation
{
    string donationID;
    string donorID;

    string foodType;

    double totalQty;
    double remainingQty;

    int expiryTime;

    bool readyToEat;

    DonationStatus status;

    bool inWaitingQueue = false;
};


struct DonationHeapNode
{
    int expiryTime;
    string donationID;
    int insertionOrder;
};

enum EventType
{
    PICKUP_EVENT,
    DELIVERY_EVENT
};

struct SimulationEvent
{
    int eventTime;
    string deliveryID;
    EventType eventType;
    int insertionOrder;
};


class DonationExpiryMinHeap
{
private:
    vector<DonationHeapNode> heap;
    int orderCounter = 0;


    bool hasHigherPriority(const DonationHeapNode &a,
                           const DonationHeapNode &b)
    {
        if (a.expiryTime != b.expiryTime)
            return a.expiryTime < b.expiryTime;

        return a.insertionOrder < b.insertionOrder;
    }


    void heapifyUp(int index)
    {
        while (index > 0)
        {
            int parent = (index - 1) / 2;

            if (hasHigherPriority(heap[index], heap[parent]))
            {
                swap(heap[index], heap[parent]);
                index = parent;
            }
            else
            {
                break;
            }
        }
    }


    void heapifyDown(int index)
    {
        int n = heap.size();

        while (true)
        {
            int smallest = index;
            int left = 2 * index + 1;
            int right = 2 * index + 2;

            if (left < n &&
                hasHigherPriority(heap[left], heap[smallest]))
            {
                smallest = left;
            }

            if (right < n &&
                hasHigherPriority(heap[right], heap[smallest]))
            {
                smallest = right;
            }

            if (smallest != index)
            {
                swap(heap[index], heap[smallest]);
                index = smallest;
            }
            else
            {
                break;
            }
        }
    }

public:
    void clear()
    {
        heap.clear();
        orderCounter = 0;
    }


    void push(int expiry, string id)
    {
        DonationHeapNode node;
        node.expiryTime = expiry;
        node.donationID = id;
        node.insertionOrder = orderCounter++;

        heap.push_back(node);
        heapifyUp(heap.size() - 1);
    }


    bool peek(DonationHeapNode &result) const
    {
        if (heap.empty())
            return false;

        result = heap[0];
        return true;
    }


    void pop()
    {
        if (heap.empty())
            return;

        heap[0] = heap.back();
        heap.pop_back();

        if (!heap.empty())
            heapifyDown(0);
    }

    bool empty() const
    {
        return heap.empty();
    }

    int size() const
    {
        return heap.size();
    }

    vector<DonationHeapNode> toVector() const
    {
        return heap;
    }
};

class EventMinHeap
{
private:
    vector<SimulationEvent> heap;
    int nextOrder = 0;

    bool hasHigherPriority(
        const SimulationEvent &a,
        const SimulationEvent &b)
    {
        if (a.eventTime != b.eventTime)
        {
            return a.eventTime < b.eventTime;
        }

        return a.insertionOrder < b.insertionOrder;
    }

    void heapifyUp(int index)
    {
        while (index > 0)
        {
            int parent = (index - 1) / 2;

            if (hasHigherPriority(heap[index], heap[parent]))
            {
                swap(heap[index], heap[parent]);
                index = parent;
            }
            else
            {
                break;
            }
        }
    }

    void heapifyDown(int index)
    {
        int size = static_cast<int>(heap.size());

        while (true)
        {
            int smallest = index;
            int left = 2 * index + 1;
            int right = 2 * index + 2;

            if (left < size &&
                hasHigherPriority(heap[left], heap[smallest]))
            {
                smallest = left;
            }

            if (right < size &&
                hasHigherPriority(heap[right], heap[smallest]))
            {
                smallest = right;
            }

            if (smallest == index)
            {
                break;
            }

            swap(heap[index], heap[smallest]);
            index = smallest;
        }
    }

public:
    void push(SimulationEvent event)
    {
        event.insertionOrder = nextOrder++;
        heap.push_back(event);
        heapifyUp(static_cast<int>(heap.size()) - 1);
    }

    bool empty() const
    {
        return heap.empty();
    }

    int size() const
    {
        return static_cast<int>(heap.size());
    }

    SimulationEvent peek() const
    {
        return heap.front();
    }

    SimulationEvent pop()
    {
        SimulationEvent result = heap.front();

        heap[0] = heap.back();
        heap.pop_back();

        if (!heap.empty())
        {
            heapifyDown(0);
        }

        return result;
    }

    void clear()
    {
        heap.clear();
        nextOrder = 0;
    }


    vector<SimulationEvent> toVector() const
    {
        return heap;
    }
};





template <typename T>
class FIFOQueue
{
private:
    struct Node
    {
        T data;
        Node *next;
    };

    Node *head;
    Node *tail;
    int count;

public:
    FIFOQueue() : head(nullptr), tail(nullptr), count(0) {}

    ~FIFOQueue()
    {
        clear();
    }

    FIFOQueue(const FIFOQueue &) = delete;
    FIFOQueue &operator=(const FIFOQueue &) = delete;


    void enqueue(const T &val)
    {
        Node *newNode = new Node{val, nullptr};
        if (tail == nullptr)
        {
            head = newNode;
            tail = newNode;
        }
        else
        {
            tail->next = newNode;
            tail = newNode;
        }
        ++count;
    }


    bool dequeue(T &out)
    {
        if (head == nullptr)
        {
            return false;
        }
        Node *oldHead = head;
        out = oldHead->data;
        head = head->next;
        if (head == nullptr)
        {
            tail = nullptr;
        }
        delete oldHead;
        --count;
        return true;
    }


    bool front(T &out) const
    {
        if (head == nullptr)
        {
            return false;
        }
        out = head->data;
        return true;
    }

    bool empty() const
    {
        return count == 0;
    }

    int size() const
    {
        return count;
    }

    void clear()
    {
        Node *curr = head;
        while (curr != nullptr)
        {
            Node *nextNode = curr->next;
            delete curr;
            curr = nextNode;
        }
        head = nullptr;
        tail = nullptr;
        count = 0;
    }


    vector<T> toVector() const
    {
        vector<T> items;
        items.reserve(count);
        Node *curr = head;
        while (curr != nullptr)
        {
            items.push_back(curr->data);
            curr = curr->next;
        }
        return items;
    }
};


class LocationGraph
{
private:
    unordered_map<string, vector<pair<string, double>>> adjList;

public:
    void clear()
    {
        adjList.clear();
    }


    void addEdge(string from, string to, double distance)
    {
        adjList[from].push_back({to, distance});
        adjList[to].push_back({from, distance});
    }


    double shortestDistance(string source, string destination)
    {
        if (adjList.find(source) == adjList.end() ||
            adjList.find(destination) == adjList.end())
        {
            return -1;
        }

        unordered_map<string, double> dist;

        for (const auto &location : adjList)
        {
            dist[location.first] = numeric_limits<double>::infinity();
        }


        priority_queue<
            pair<double, string>,
            vector<pair<double, string>>,
            greater<pair<double, string>>>
            pq;

        dist[source] = 0;
        pq.push({0, source});

        while (!pq.empty())
        {
            double currentDistance = pq.top().first;
            string currentLocation = pq.top().second;

            pq.pop();

            if (currentDistance > dist[currentLocation])
            {
                continue;
            }

            if (currentLocation == destination)
            {
                return currentDistance;
            }

            for (const auto &neighbour : adjList[currentLocation])
            {
                string nextLocation = neighbour.first;
                double roadDistance = neighbour.second;

                double newDistance = currentDistance + roadDistance;

                if (newDistance < dist[nextLocation])
                {
                    dist[nextLocation] = newDistance;
                    pq.push({newDistance, nextLocation});
                }
            }
        }

        return -1;
    }


    struct PathResult
    {
        double distance;
        vector<string> path;
    };


    PathResult shortestPath(string source, string destination)
    {
        PathResult result{-1, {}};

        if (adjList.find(source) == adjList.end() ||
            adjList.find(destination) == adjList.end())
        {
            return result;
        }

        unordered_map<string, double> dist;
        unordered_map<string, string> parent;

        for (const auto &location : adjList)
        {
            dist[location.first] = numeric_limits<double>::infinity();
        }

        priority_queue<
            pair<double, string>,
            vector<pair<double, string>>,
            greater<pair<double, string>>>
            pq;

        dist[source] = 0;
        pq.push({0, source});

        while (!pq.empty())
        {
            double currentDistance = pq.top().first;
            string currentLocation = pq.top().second;
            pq.pop();

            if (currentDistance > dist[currentLocation])
            {
                continue;
            }

            if (currentLocation == destination)
            {
                result.distance = currentDistance;
                string curr = destination;
                while (curr != source)
                {
                    result.path.push_back(curr);
                    curr = parent[curr];
                }
                result.path.push_back(source);
                reverse(result.path.begin(), result.path.end());
                return result;
            }

            for (const auto &neighbour : adjList[currentLocation])
            {
                string nextLocation = neighbour.first;
                double roadDistance = neighbour.second;
                double newDistance = currentDistance + roadDistance;

                if (newDistance < dist[nextLocation])
                {
                    dist[nextLocation] = newDistance;
                    parent[nextLocation] = currentLocation;
                    pq.push({newDistance, nextLocation});
                }
            }
        }

        return result;
    }


    vector<string> getNodes() const
    {
        vector<string> nodes;
        nodes.reserve(adjList.size());
        for (const auto &entry : adjList)
        {
            nodes.push_back(entry.first);
        }
        sort(nodes.begin(), nodes.end());
        return nodes;
    }


    struct GraphEdge
    {
        string from;
        string to;
        double distance;
    };

    vector<GraphEdge> getUndirectedEdges() const
    {
        vector<GraphEdge> edges;
        for (const auto &entry : adjList)
        {
            const string &from = entry.first;
            for (const auto &neighbour : entry.second)
            {
                const string &to = neighbour.first;
                if (from < to)
                {
                    edges.push_back({from, to, neighbour.second});
                }
            }
        }
        sort(edges.begin(), edges.end(), [](const GraphEdge &a, const GraphEdge &b) {
            if (a.from != b.from) return a.from < b.from;
            return a.to < b.to;
        });
        return edges;
    }


    unordered_map<string, vector<pair<string, double>>> getAdjacencyList() const
    {
        unordered_map<string, vector<pair<string, double>>> sortedMap;
        for (const auto &entry : adjList)
        {
            vector<pair<string, double>> neighbors = entry.second;
            sort(neighbors.begin(), neighbors.end(),
                 [](const pair<string, double> &a, const pair<string, double> &b) {
                     return a.first < b.first;
                 });
            sortedMap[entry.first] = neighbors;
        }
        return sortedMap;
    }
};





struct Delivery
{
    string deliveryID;

    string donationID;
    string receiverID;
    string volunteerID;

    double qty;

    DeliveryStatus status;

    int pickupTime;
    int completionTime;
};





class Clock
{
private:
    int now;
    int startHour;
    int startMinute;

public:
    Clock()
    {
        now = 0;

        startHour = 14;
        startMinute = 0;
    }

    int getNow() const
    {
        return now;
    }

    bool advanceBy(int minutes)
    {
        if (minutes <= 0)
        {
            return false;
        }

        now += minutes;
        return true;
    }


    static string formatTime(int minutes)
    {
        int totalMinutes = 14 * 60 + 0 + minutes;

        int day = totalMinutes / 1440 + 1;
        int hour = (totalMinutes / 60) % 24;
        int minute = totalMinutes % 60;

        stringstream ss;
        ss << "Day " << day << ", "
           << setfill('0') << setw(2) << hour
           << ":"
           << setfill('0') << setw(2) << minute;

        return ss.str();
    }

    string getFormattedTime() const
    {
        return formatTime(now);
    }
};


string formatKg(double kg)
{
    stringstream ss;
    ss << fixed << setprecision(1) << kg;
    return ss.str();
}





class IDGenerator
{
private:
    unordered_map<string, int> counters;

public:
    string generateID(const string &prefix)
    {
        counters[prefix]++;

        stringstream ss;
        ss << prefix
           << setfill('0') << setw(3)
           << counters[prefix];

        return ss.str();
    }
};





template <typename T>
class RecordStore
{
private:

    struct Node
    {
        string key;
        T value;
        Node *next;
    };

    vector<Node *> buckets;
    size_t initialBucketCount;
    int count;
    double maxLoadFactor;

    size_t hashKey(const string &key, size_t mod) const
    {
        unsigned long long h = 0;
        for (unsigned char c : key)
        {
            h = h * 31ULL + c;
        }
        return static_cast<size_t>(h % mod);
    }

    void rehash(size_t newBucketCount)
    {
        vector<Node *> newBuckets(newBucketCount, nullptr);
        for (size_t i = 0; i < buckets.size(); ++i)
        {
            Node *curr = buckets[i];
            while (curr != nullptr)
            {
                Node *nextNode = curr->next;
                size_t newIdx = hashKey(curr->key, newBucketCount);
                curr->next = newBuckets[newIdx];
                newBuckets[newIdx] = curr;
                curr = nextNode;
            }
        }
        buckets.swap(newBuckets);
    }

public:
    RecordStore(size_t initialBuckets = 16, double maxLoad = 0.75)
        : initialBucketCount(initialBuckets > 0 ? initialBuckets : 1),
          count(0),
          maxLoadFactor(maxLoad)
    {
        buckets.assign(initialBucketCount, nullptr);
    }

    ~RecordStore()
    {
        clear();
    }

    RecordStore(const RecordStore &) = delete;
    RecordStore &operator=(const RecordStore &) = delete;

    void clear()
    {
        for (size_t i = 0; i < buckets.size(); ++i)
        {
            Node *curr = buckets[i];
            while (curr != nullptr)
            {
                Node *nextNode = curr->next;
                delete curr;
                curr = nextNode;
            }
            buckets[i] = nullptr;
        }
        buckets.assign(initialBucketCount, nullptr);
        count = 0;
    }


    bool insert(const string &id, const T &record)
    {
        size_t idx = hashKey(id, buckets.size());
        Node *curr = buckets[idx];
        while (curr != nullptr)
        {
            if (curr->key == id)
            {
                return false;
            }
            curr = curr->next;
        }


        if (static_cast<double>(count + 1) / static_cast<double>(buckets.size()) > maxLoadFactor)
        {
            rehash(buckets.size() * 2);
            idx = hashKey(id, buckets.size());
        }

        Node *newNode = new Node{id, record, buckets[idx]};
        buckets[idx] = newNode;
        ++count;
        return true;
    }


    T *find(const string &id)
    {
        size_t idx = hashKey(id, buckets.size());
        Node *curr = buckets[idx];
        while (curr != nullptr)
        {
            if (curr->key == id)
            {
                return &(curr->value);
            }
            curr = curr->next;
        }
        return nullptr;
    }


    bool update(const string &id, const T &record)
    {
        T *existing = find(id);
        if (existing == nullptr)
        {
            return false;
        }
        *existing = record;
        return true;
    }


    bool remove(const string &id)
    {
        size_t idx = hashKey(id, buckets.size());
        Node *curr = buckets[idx];
        Node *prev = nullptr;
        while (curr != nullptr)
        {
            if (curr->key == id)
            {
                if (prev == nullptr)
                {
                    buckets[idx] = curr->next;
                }
                else
                {
                    prev->next = curr->next;
                }
                delete curr;
                --count;
                return true;
            }
            prev = curr;
            curr = curr->next;
        }
        return false;
    }


    bool contains(const string &id) const
    {
        size_t idx = hashKey(id, buckets.size());
        Node *curr = buckets[idx];
        while (curr != nullptr)
        {
            if (curr->key == id)
            {
                return true;
            }
            curr = curr->next;
        }
        return false;
    }


    int size() const
    {
        return count;
    }


    vector<T> getAll() const
    {
        vector<pair<string, T>> sortedItems;
        sortedItems.reserve(count);
        for (size_t i = 0; i < buckets.size(); ++i)
        {
            Node *curr = buckets[i];
            while (curr != nullptr)
            {
                sortedItems.push_back({curr->key, curr->value});
                curr = curr->next;
            }
        }
        sort(sortedItems.begin(), sortedItems.end(),
             [](const pair<string, T> &a, const pair<string, T> &b) {
                 return a.first < b.first;
             });

        vector<T> result;
        result.reserve(sortedItems.size());
        for (const auto &item : sortedItems)
        {
            result.push_back(item.second);
        }

        return result;
    }

    struct BucketEntry
    {
        size_t index;
        size_t chainLength;
        vector<string> keys;
    };

    struct BucketInfo
    {
        int size;
        size_t bucketCount;
        double loadFactor;
        vector<BucketEntry> buckets;
    };


    BucketInfo bucketInfo() const
    {
        BucketInfo info;
        info.size = count;
        info.bucketCount = buckets.size();
        info.loadFactor = static_cast<double>(count) / static_cast<double>(buckets.size());

        for (size_t i = 0; i < buckets.size(); ++i)
        {
            if (buckets[i] != nullptr)
            {
                BucketEntry entry;
                entry.index = i;
                Node *curr = buckets[i];
                while (curr != nullptr)
                {
                    entry.keys.push_back(curr->key);
                    curr = curr->next;
                }
                entry.chainLength = entry.keys.size();
                sort(entry.keys.begin(), entry.keys.end());
                info.buckets.push_back(entry);
            }
        }

        return info;
    }
};





RecordStore<Donor> donorStore;
RecordStore<shared_ptr<Receiver>> receiverStore;
RecordStore<Volunteer> volunteerStore;
RecordStore<FoodDonation> donationStore;
DonationExpiryMinHeap donationExpiryHeap;
EventMinHeap eventHeap;
RecordStore<Delivery> deliveryStore;
FIFOQueue<string> waitingQueue;
bool autoMatchEnabled = false;
vector<string> eventLog;

IDGenerator idGenerator;
Clock simulationClock;
LocationGraph locationGraph;


double totalKgDelivered = 0.0;
double totalKgWasted = 0.0;

void logEvent(string message)
{
    string entry = simulationClock.getFormattedTime() + " | " + message;
    eventLog.push_back(entry);
}





void seedGraph()
{
    locationGraph.addEdge("L001", "L002", 5);
    locationGraph.addEdge("L001", "L003", 10);
    locationGraph.addEdge("L002", "L003", 2);
    locationGraph.addEdge("L002", "L004", 7);
    locationGraph.addEdge("L003", "L005", 4);
    locationGraph.addEdge("L004", "L005", 3);
    locationGraph.addEdge("L004", "L006", 8);
    locationGraph.addEdge("L005", "L007", 6);
    locationGraph.addEdge("L006", "L008", 5);
    locationGraph.addEdge("L007", "L008", 2);
    locationGraph.addEdge("L008", "L009", 4);
    locationGraph.addEdge("L009", "L010", 3);
}





int calculateTravelTime(double distanceKm)
{
    if (distanceKm < 0)
    {
        return -1;
    }

    double timeHours = distanceKm / VOLUNTEER_SPEED;
    double timeMinutes = timeHours * 60;
    return static_cast<int>(ceil(timeMinutes));
}

double calculateReceiverScore(
    const Receiver &receiver,
    double donationQty,
    double distanceKm,
    double maxDistanceKm)
{

    double priorityScore =
        (static_cast<int>(receiver.needPriority) - 1) / 2.0;


    double quantityFit =
        min(receiver.remainingNeedQty, donationQty) / donationQty;


    double closenessScore = 0;

    if (maxDistanceKm > 0)
    {
        closenessScore = 1.0 - (distanceKm / maxDistanceKm);
        closenessScore = max(0.0, closenessScore);
    }
    else if (distanceKm == 0)
    {
        closenessScore = 1.0;
    }


    double finalScore =
        (0.40 * priorityScore) +
        (0.35 * quantityFit) +
        (0.25 * closenessScore);

    return finalScore;
}

enum class FeasibilityStatus
{
    FEASIBLE,
    EXPIRES_BEFORE_PICKUP,
    EXPIRES_DURING_DELIVERY,
    NO_AVAILABLE_VOLUNTEER,
    NO_ROUTE
};

struct FeasibilityAssessment
{
    FeasibilityStatus status = FeasibilityStatus::NO_AVAILABLE_VOLUNTEER;
    string volunteerID = "";
    int totalTravelMinutes = 0;
    int pickupMinutes = 0;
    int deliveryMinutes = 0;
    string reason = "";
};



FeasibilityAssessment assessVolunteerFeasibility(
    const FoodDonation &donation,
    const Receiver &receiver)
{
    FeasibilityAssessment assessment;

    Donor *donor = donorStore.find(donation.donorID);
    if (donor == nullptr)
    {
        assessment.status = FeasibilityStatus::NO_ROUTE;
        assessment.reason = "Donor record not found.";
        return assessment;
    }

    int currentTime = simulationClock.getNow();


    if (currentTime >= donation.expiryTime || donation.status == DonationStatus::EXPIRED)
    {
        assessment.status = FeasibilityStatus::EXPIRES_BEFORE_PICKUP;
        assessment.reason = "Food will expire before the volunteer reaches the donor for pickup.";
        return assessment;
    }


    double deliveryDistance = locationGraph.shortestDistance(
        donor->locationId,
        receiver.locationId);

    if (deliveryDistance < 0)
    {
        assessment.status = FeasibilityStatus::NO_ROUTE;
        assessment.reason = "No route available between donor (" + donor->locationId + ") and receiver (" + receiver.locationId + ").";
        return assessment;
    }

    int deliveryTime = calculateTravelTime(deliveryDistance);

    vector<Volunteer> volunteers = volunteerStore.getAll();
    if (volunteers.empty())
    {
        assessment.status = FeasibilityStatus::NO_AVAILABLE_VOLUNTEER;
        assessment.reason = "No volunteers registered in the network.";
        return assessment;
    }

    string bestVolunteerID = "";
    int minimumTravelTime = numeric_limits<int>::max();
    int bestPickupTime = 0;

    int availableCount = 0;
    int routedCount = 0;
    bool anyPickupBeforeExpiry = false;

    for (const auto &volunteer : volunteers)
    {

        if (volunteer.freeAt > currentTime)
        {
            continue;
        }
        availableCount++;


        double pickupDistance = locationGraph.shortestDistance(
            volunteer.currentLocation,
            donor->locationId);

        if (pickupDistance < 0)
        {
            continue;
        }
        routedCount++;

        int pickupTime = calculateTravelTime(pickupDistance);
        int totalTime = pickupTime + deliveryTime;

        int reachDonorTime = currentTime + pickupTime;
        int deliveryCompletionTime = currentTime + totalTime;

        if (reachDonorTime <= donation.expiryTime)
        {
            anyPickupBeforeExpiry = true;
        }


        if (deliveryCompletionTime <= donation.expiryTime)
        {
            if (totalTime < minimumTravelTime)
            {
                minimumTravelTime = totalTime;
                bestVolunteerID = volunteer.volunteerID;
                bestPickupTime = pickupTime;
            }
        }
    }


    if (!bestVolunteerID.empty())
    {
        assessment.status = FeasibilityStatus::FEASIBLE;
        assessment.volunteerID = bestVolunteerID;
        assessment.totalTravelMinutes = minimumTravelTime;
        assessment.pickupMinutes = bestPickupTime;
        assessment.deliveryMinutes = deliveryTime;
        assessment.reason = "Delivery is feasible.";
        return assessment;
    }


    if (availableCount == 0)
    {
        assessment.status = FeasibilityStatus::NO_AVAILABLE_VOLUNTEER;
        assessment.reason = "No volunteer currently available (all volunteers are busy).";
        return assessment;
    }

    if (routedCount == 0)
    {
        assessment.status = FeasibilityStatus::NO_ROUTE;
        assessment.reason = "No route available between available volunteers and donor.";
        return assessment;
    }

    if (!anyPickupBeforeExpiry)
    {

        assessment.status = FeasibilityStatus::EXPIRES_BEFORE_PICKUP;
        assessment.reason = "Food will expire before the volunteer reaches the donor for pickup.";
        return assessment;
    }
    else
    {

        assessment.status = FeasibilityStatus::EXPIRES_DURING_DELIVERY;
        assessment.reason = "Food will expire before reaching the receiver. The delivery cannot be completed within the food's expiry time.";
        return assessment;
    }
}

string findFeasibleVolunteer(
    const FoodDonation &donation,
    const Receiver &receiver,
    int &totalTravelMinutes)
{
    FeasibilityAssessment assessment = assessVolunteerFeasibility(donation, receiver);
    if (assessment.status == FeasibilityStatus::FEASIBLE)
    {
        totalTravelMinutes = assessment.totalTravelMinutes;
        return assessment.volunteerID;
    }
    totalTravelMinutes = 0;
    return "";
}

string findFeasibleVolunteer(
    const FoodDonation &donation,
    const Receiver &receiver,
    int &totalTravelMinutes,
    string &failureReason)
{
    FeasibilityAssessment assessment = assessVolunteerFeasibility(donation, receiver);
    totalTravelMinutes = assessment.totalTravelMinutes;
    failureReason = assessment.reason;
    if (assessment.status == FeasibilityStatus::FEASIBLE)
    {
        return assessment.volunteerID;
    }
    return "";
}

shared_ptr<Receiver> selectBestReceiver(const FoodDonation &donation)
{
    cout << "\n--- GREEDY RECEIVER SELECTION ---\n";


    Donor *donor = donorStore.find(donation.donorID);
    if (donor == nullptr)
    {
        cout << "Donor record not found!\n";
        return nullptr;
    }

    struct Candidate
    {
        shared_ptr<Receiver> receiver;
        double distance;
        string volunteerID;
        int totalTravelMinutes;
    };

    vector<Candidate> candidates;
    double maxDistance = 0;


    vector<shared_ptr<Receiver>> receivers = receiverStore.getAll();

    for (const auto &receiver : receivers)
    {
        double allocationQty =
            min(donation.remainingQty, receiver->remainingNeedQty);


        if (allocationQty < MIN_FOOD_QTY)
            continue;


        if (!receiver->canAccept(
                donation.foodType,
                allocationQty,
                donation.readyToEat))
        {
            continue;
        }


        double distance = locationGraph.shortestDistance(
            donor->locationId,
            receiver->locationId);

        if (distance < 0)
            continue;


        int totalTravelMinutes = 0;
        string failureReason = "";
        string volunteerID = findFeasibleVolunteer(
            donation,
            *receiver,
            totalTravelMinutes,
            failureReason);

        if (volunteerID == "")
        {
            cout << "\nSkipping " << receiver->name
                 << " - " << failureReason << "\n";
            continue;
        }

        candidates.push_back({receiver,
                              distance,
                              volunteerID,
                              totalTravelMinutes});

        maxDistance = max(maxDistance, distance);
    }

    if (candidates.empty())
    {
        cout << "No eligible receiver with a feasible delivery route found!\n";
        return nullptr;
    }


    shared_ptr<Receiver> bestReceiver = nullptr;
    double highestScore = -1;

    for (const auto &candidate : candidates)
    {
        double score = calculateReceiverScore(
            *candidate.receiver,
            donation.remainingQty,
            candidate.distance,
            maxDistance);

        cout << "\nReceiver: " << candidate.receiver->name;
        cout << "\nDistance: " << candidate.distance << " km";
        cout << "\nFeasible Volunteer: " << candidate.volunteerID;
        cout << "\nTotal Travel Time: "
             << candidate.totalTravelMinutes << " minutes";
        cout << "\nScore: " << fixed << setprecision(3) << score << "\n";

        if (score > highestScore)
        {
            highestScore = score;
            bestReceiver = candidate.receiver;
        }
    }

    cout << "\n-----------------------------\n";
    cout << "BEST RECEIVER SELECTED!\n";
    cout << "Receiver ID: " << bestReceiver->receiverID << "\n";
    cout << "Receiver Name: " << bestReceiver->name << "\n";
    cout << "Receiver Type: " << bestReceiver->getReceiverType() << "\n";
    cout << "Final Score: " << highestScore << "\n";

    return bestReceiver;
}






struct ScoreBreakdown
{
    double priorityScore;
    double quantityFit;
    double closenessScore;
    double finalScore;
};


ScoreBreakdown calculateReceiverScoreBreakdown(
    const Receiver &receiver,
    double donationQty,
    double distanceKm,
    double maxDistanceKm)
{
    double priorityScore =
        (static_cast<int>(receiver.needPriority) - 1) / 2.0;

    double quantityFit =
        min(receiver.remainingNeedQty, donationQty) / donationQty;

    double closenessScore = 0.0;
    if (maxDistanceKm > 0)
    {
        closenessScore = 1.0 - (distanceKm / maxDistanceKm);
        closenessScore = max(0.0, closenessScore);
    }
    else if (distanceKm == 0)
    {
        closenessScore = 1.0;
    }

    double finalScore =
        (0.40 * priorityScore) +
        (0.35 * quantityFit) +
        (0.25 * closenessScore);

    return {priorityScore, quantityFit, closenessScore, finalScore};
}

struct ReceiverCandidateTrace
{
    string receiverID;
    string receiverName;
    string receiverType;
    string locationId;
    double distanceKm;
    string volunteerID;
    int travelMinutes;
    ScoreBreakdown score;
};

struct SkippedReceiverTrace
{
    string receiverID;
    string receiverName;
    string receiverType;
    string reason;
};

struct CreatedDeliveryTrace
{
    bool created = false;
    string deliveryID;
    string donationID;
    string receiverID;
    string receiverName;
    string volunteerID;
    double qty = 0.0;
    int pickupTime = 0;
    string pickupTimeFormatted;
    int completionTime = 0;
    string completionTimeFormatted;
};

struct AllocationRoundTrace
{
    int roundNumber = 0;
    double remainingDonationQty = 0.0;
    vector<ReceiverCandidateTrace> candidates;
    vector<SkippedReceiverTrace> skipped;
    string selectedReceiverID;
    string selectedReceiverName;
    double selectedScore = 0.0;

    string winnerReceiverID;
    string winnerReceiverName;
    double winnerScore = 0.0;
    CreatedDeliveryTrace delivery;
    string note;
};

struct AllocationResult
{
    bool eligible = false;
    string message;
    string donationID;
    string donorID;
    string foodType;
    double initialQty = 0.0;
    double leftoverQty = 0.0;
    string status;
    vector<CreatedDeliveryTrace> deliveriesCreated;
    vector<AllocationRoundTrace> rounds;
};


shared_ptr<Receiver> selectBestReceiverWithTrace(
    const FoodDonation &donation,
    vector<ReceiverCandidateTrace> &candidatesTrace,
    vector<SkippedReceiverTrace> &skippedTrace,
    double &selectedScore)
{
    candidatesTrace.clear();
    skippedTrace.clear();
    selectedScore = -1.0;

    Donor *donor = donorStore.find(donation.donorID);
    if (donor == nullptr)
    {
        return nullptr;
    }

    struct Candidate
    {
        shared_ptr<Receiver> receiver;
        double distance;
        string volunteerID;
        int totalTravelMinutes;
    };

    vector<Candidate> candidates;
    double maxDistance = 0.0;

    vector<shared_ptr<Receiver>> receivers = receiverStore.getAll();
    for (const auto &receiver : receivers)
    {
        double allocationQty = min(donation.remainingQty, receiver->remainingNeedQty);

        if (allocationQty < MIN_FOOD_QTY)
        {
            skippedTrace.push_back({
                receiver->receiverID,
                receiver->name,
                receiver->getReceiverType(),
                "below minimum quantity"
            });
            continue;
        }

        if (!receiver->canAccept(donation.foodType, allocationQty, donation.readyToEat))
        {
            string reason = "food type mismatch";
            if (donation.foodType == receiver->foodType &&
                receiver->getReceiverType() == "Street Spot" &&
                !donation.readyToEat)
            {
                reason = "requires ready-to-eat food";
            }
            skippedTrace.push_back({
                receiver->receiverID,
                receiver->name,
                receiver->getReceiverType(),
                reason
            });
            continue;
        }

        double distance = locationGraph.shortestDistance(donor->locationId, receiver->locationId);
        if (distance < 0)
        {
            skippedTrace.push_back({
                receiver->receiverID,
                receiver->name,
                receiver->getReceiverType(),
                "no route"
            });
            continue;
        }

        int totalTravelMinutes = 0;
        string failureReason = "";
        string volunteerID = findFeasibleVolunteer(donation, *receiver, totalTravelMinutes, failureReason);
        if (volunteerID == "")
        {
            skippedTrace.push_back({
                receiver->receiverID,
                receiver->name,
                receiver->getReceiverType(),
                failureReason
            });
            continue;
        }

        candidates.push_back({receiver, distance, volunteerID, totalTravelMinutes});
        maxDistance = max(maxDistance, distance);
    }

    if (candidates.empty())
    {
        return nullptr;
    }

    shared_ptr<Receiver> bestReceiver = nullptr;
    double highestScore = -1.0;

    for (const auto &candidate : candidates)
    {
        ScoreBreakdown breakdown = calculateReceiverScoreBreakdown(
            *candidate.receiver,
            donation.remainingQty,
            candidate.distance,
            maxDistance);

        candidatesTrace.push_back({
            candidate.receiver->receiverID,
            candidate.receiver->name,
            candidate.receiver->getReceiverType(),
            candidate.receiver->locationId,
            candidate.distance,
            candidate.volunteerID,
            candidate.totalTravelMinutes,
            breakdown
        });

        if (breakdown.finalScore > highestScore)
        {
            highestScore = breakdown.finalScore;
            bestReceiver = candidate.receiver;
        }
    }

    selectedScore = highestScore;
    return bestReceiver;
}

string getDonationStatusName(DonationStatus status)
{
    switch (status)
    {
    case DonationStatus::AVAILABLE: return "AVAILABLE";
    case DonationStatus::WAITING: return "WAITING";
    case DonationStatus::PARTIALLY_ALLOCATED: return "PARTIALLY ALLOCATED";
    case DonationStatus::FULLY_ALLOCATED: return "FULLY ALLOCATED";
    case DonationStatus::EXPIRED: return "EXPIRED";
    }
    return "UNKNOWN";
}


AllocationResult allocateDonationById(const string &donationID)
{
    AllocationResult result;
    result.donationID = donationID;

    FoodDonation *donation = donationStore.find(donationID);
    if (donation == nullptr)
    {
        result.message = "Donation '" + donationID + "' was not found.";
        return result;
    }

    result.donorID = donation->donorID;
    result.foodType = donation->foodType;
    result.initialQty = donation->remainingQty;
    result.leftoverQty = donation->remainingQty;
    result.status = getDonationStatusName(donation->status);

    if (simulationClock.getNow() >= donation->expiryTime ||
        donation->status == DonationStatus::EXPIRED)
    {
        donation->status = DonationStatus::EXPIRED;
        result.status = "EXPIRED";
        result.message = "Donation " + donationID + " has expired and cannot be allocated.";
        return result;
    }

    if (donation->status == DonationStatus::FULLY_ALLOCATED ||
        donation->remainingQty < MIN_FOOD_QTY)
    {
        result.message = "Donation " + donationID + " has less than " +
                         formatKg(MIN_FOOD_QTY) + " kg remaining.";
        return result;
    }

    Donor *donor = donorStore.find(donation->donorID);
    if (donor == nullptr)
    {
        result.message = "Donor record for donation " + donationID + " was not found.";
        return result;
    }

    result.eligible = true;
    int roundNumber = 0;

    while (donation->remainingQty >= MIN_FOOD_QTY)
    {
        roundNumber++;
        AllocationRoundTrace round;
        round.roundNumber = roundNumber;
        round.remainingDonationQty = donation->remainingQty;

        shared_ptr<Receiver> receiver = selectBestReceiverWithTrace(
            *donation,
            round.candidates,
            round.skipped,
            round.selectedScore);

        round.winnerScore = round.selectedScore;

        if (!receiver)
        {
            string noteMsg = "No eligible receiver available.";
            bool hasCaseA = false;
            bool hasCaseB = false;
            bool hasNoVol = false;

            for (const auto &sk : round.skipped)
            {
                if (sk.reason.find("Food will expire before the volunteer reaches") != string::npos)
                {
                    hasCaseA = true;
                }
                else if (sk.reason.find("Food will expire before reaching the receiver") != string::npos)
                {
                    hasCaseB = true;
                }
                else if (sk.reason.find("No available volunteer") != string::npos ||
                         sk.reason.find("No volunteer currently available") != string::npos)
                {
                    hasNoVol = true;
                }
            }

            if (hasCaseA && !hasCaseB)
            {
                noteMsg = "Food will expire before the volunteer reaches the donor for pickup.";
            }
            else if (hasCaseB && !hasCaseA)
            {
                noteMsg = "Food will expire before reaching the receiver. The delivery cannot be completed within the food's expiry time.";
            }
            else if (hasCaseA && hasCaseB)
            {
                noteMsg = "Food will expire before pickup or delivery can be completed within the food's expiry time.";
            }
            else if (hasNoVol)
            {
                noteMsg = "No available volunteer can accept deliveries at this time.";
            }
            else if (!round.skipped.empty())
            {
                noteMsg = "No eligible receiver available: " + round.skipped[0].reason + ".";
            }

            round.note = noteMsg;
            result.rounds.push_back(round);
            break;
        }

        round.selectedReceiverID = receiver->receiverID;
        round.selectedReceiverName = receiver->name;
        round.winnerReceiverID = receiver->receiverID;
        round.winnerReceiverName = receiver->name;

        int totalTravelTime = 0;
        string failureReason = "";
        string volunteerID = findFeasibleVolunteer(*donation, *receiver, totalTravelTime, failureReason);
        if (volunteerID.empty())
        {
            round.note = failureReason.empty() ? ("No feasible volunteer available for " + receiver->name + ".") : failureReason;
            result.rounds.push_back(round);
            break;
        }

        Volunteer *volunteer = volunteerStore.find(volunteerID);
        if (!volunteer)
        {
            round.note = "Volunteer record not found.";
            result.rounds.push_back(round);
            break;
        }

        double allocationQty = min(donation->remainingQty, receiver->remainingNeedQty);
        if (allocationQty < MIN_FOOD_QTY)
        {
            round.note = "Allocation quantity is below minimum food quantity.";
            result.rounds.push_back(round);
            break;
        }

        double pickupDistance = locationGraph.shortestDistance(volunteer->currentLocation, donor->locationId);
        double deliveryDistance = locationGraph.shortestDistance(donor->locationId, receiver->locationId);
        if (pickupDistance < 0 || deliveryDistance < 0)
        {
            round.note = "Route not available.";
            result.rounds.push_back(round);
            break;
        }

        int pickupTravelTime = calculateTravelTime(pickupDistance);
        int currentTime = simulationClock.getNow();
        int completionTime = currentTime + totalTravelTime;

        if (currentTime + pickupTravelTime > donation->expiryTime)
        {
            round.note = "Food will expire before the volunteer reaches the donor for pickup.";
            result.rounds.push_back(round);
            break;
        }

        if (completionTime > donation->expiryTime)
        {
            round.note = "Food will expire before reaching the receiver. The delivery cannot be completed within the food's expiry time.";
            result.rounds.push_back(round);
            break;
        }

        Delivery delivery;
        delivery.deliveryID = idGenerator.generateID("T");
        delivery.donationID = donationID;
        delivery.receiverID = receiver->receiverID;
        delivery.volunteerID = volunteerID;
        delivery.qty = allocationQty;
        delivery.status = DeliveryStatus::ASSIGNED;
        delivery.pickupTime = currentTime + pickupTravelTime;
        delivery.completionTime = completionTime;

        if (!deliveryStore.insert(delivery.deliveryID, delivery))
        {
            round.note = "Could not insert delivery into store.";
            result.rounds.push_back(round);
            break;
        }

        SimulationEvent pickupEvent;
        pickupEvent.eventTime = delivery.pickupTime;
        pickupEvent.deliveryID = delivery.deliveryID;
        pickupEvent.eventType = PICKUP_EVENT;
        eventHeap.push(pickupEvent);

        SimulationEvent completionEvent;
        completionEvent.eventTime = delivery.completionTime;
        completionEvent.deliveryID = delivery.deliveryID;
        completionEvent.eventType = DELIVERY_EVENT;
        eventHeap.push(completionEvent);

        donation->remainingQty -= allocationQty;
        receiver->remainingNeedQty -= allocationQty;

        if (donation->remainingQty <= 0.000001)
        {
            donation->remainingQty = 0;
            donation->status = DonationStatus::FULLY_ALLOCATED;
        }
        else
        {
            donation->status = DonationStatus::PARTIALLY_ALLOCATED;
        }

        volunteer->freeAt = completionTime;

        logEvent("Delivery " + delivery.deliveryID +
                 " created for donation " + donationID +
                 ". Quantity: " + formatKg(allocationQty) + " kg.");

        CreatedDeliveryTrace dTrace;
        dTrace.created = true;
        dTrace.deliveryID = delivery.deliveryID;
        dTrace.donationID = delivery.donationID;
        dTrace.receiverID = delivery.receiverID;
        dTrace.receiverName = receiver->name;
        dTrace.volunteerID = delivery.volunteerID;
        dTrace.qty = delivery.qty;
        dTrace.pickupTime = delivery.pickupTime;
        dTrace.pickupTimeFormatted = Clock::formatTime(delivery.pickupTime);
        dTrace.completionTime = delivery.completionTime;
        dTrace.completionTimeFormatted = Clock::formatTime(delivery.completionTime);

        round.delivery = dTrace;
        result.deliveriesCreated.push_back(dTrace);
        result.rounds.push_back(round);
    }


    if (donation->remainingQty >= MIN_FOOD_QTY &&
        donation->status != DonationStatus::EXPIRED &&
        donation->status != DonationStatus::FULLY_ALLOCATED)
    {
        if (result.deliveriesCreated.empty() && donation->status == DonationStatus::AVAILABLE)
        {
            donation->status = DonationStatus::WAITING;
        }
        if (!donation->inWaitingQueue)
        {
            waitingQueue.enqueue(donationID);
            donation->inWaitingQueue = true;
            logEvent("Donation " + donationID + " added to waiting queue (" +
                     formatKg(donation->remainingQty) + " kg remaining).");
        }
    }

    result.leftoverQty = donation->remainingQty;
    result.status = getDonationStatusName(donation->status);

    if (result.deliveriesCreated.empty())
    {
        if (!result.rounds.empty() && !result.rounds[0].note.empty())
        {
            result.message = result.rounds[0].note;
        }
        else
        {
            result.message = "No deliveries could be created for donation " + donationID + ".";
        }
    }
    else
    {
        result.message = "Created " + to_string(result.deliveriesCreated.size()) +
                         " delivery(s) for donation " + donationID + ".";
    }

    return result;
}



AllocationResult allocateMostUrgentDonation()
{
    DonationExpiryMinHeap heapCopy = donationExpiryHeap;

    while (!heapCopy.empty())
    {
        DonationHeapNode node;
        if (!heapCopy.peek(node))
        {
            break;
        }
        heapCopy.pop();
        FoodDonation *d = donationStore.find(node.donationID);

        if (d == nullptr)
        {
            continue;
        }
        if (d->status == DonationStatus::EXPIRED ||
            d->status == DonationStatus::FULLY_ALLOCATED)
        {
            continue;
        }
        if (simulationClock.getNow() >= d->expiryTime)
        {
            continue;
        }
        if (d->remainingQty < MIN_FOOD_QTY)
        {
            continue;
        }

        return allocateDonationById(d->donationID);
    }

    AllocationResult emptyResult;
    emptyResult.eligible = false;
    emptyResult.message = "No eligible donations available for allocation.";
    return emptyResult;
}

struct WaitingPassResult
{
    int checkedCount = 0;
    int droppedCount = 0;
    vector<CreatedDeliveryTrace> deliveriesCreated;
};



WaitingPassResult runWaitingQueuePass(const string &triggerReason)
{
    WaitingPassResult pass;
    int initialCount = waitingQueue.size();
    if (initialCount == 0)
    {
        return pass;
    }

    logEvent("Auto-match pass started (" + triggerReason + "), checking " +
             to_string(initialCount) + " waiting donation(s).");

    for (int i = 0; i < initialCount; ++i)
    {
        string donationID;
        if (!waitingQueue.dequeue(donationID))
        {
            break;
        }
        ++pass.checkedCount;

        FoodDonation *donation = donationStore.find(donationID);
        if (donation != nullptr)
        {
            donation->inWaitingQueue = false;
        }
        logEvent("Donation " + donationID + " dequeued from waiting queue for matching.");

        if (donation == nullptr ||
            donation->status == DonationStatus::EXPIRED ||
            donation->status == DonationStatus::FULLY_ALLOCATED ||
            donation->expiryTime <= simulationClock.getNow() ||
            donation->remainingQty < MIN_FOOD_QTY)
        {
            ++pass.droppedCount;
            continue;
        }

        AllocationResult alloc = allocateDonationById(donationID);
        for (const auto &d : alloc.deliveriesCreated)
        {
            pass.deliveriesCreated.push_back(d);
        }
    }

    return pass;
}






string getDeliveryStatusName(DeliveryStatus status)
{
    switch (status)
    {
    case DeliveryStatus::ASSIGNED:
        return "ASSIGNED";
    case DeliveryStatus::PICKED_UP:
        return "PICKED UP";
    case DeliveryStatus::DELIVERED:
        return "DELIVERED";
    }
    return "UNKNOWN";
}



vector<string> processEventsUntil(int targetTime)
{
    vector<string> producedEvents;

    while (true)
    {
        SimulationEvent nextEvent;
        DonationHeapNode nextExpiry;

        bool hasDeliveryEvent = !eventHeap.empty();
        bool hasExpiryEvent = donationExpiryHeap.peek(nextExpiry);

        bool deliveryReady =
            hasDeliveryEvent &&
            eventHeap.peek().eventTime <= targetTime;

        bool expiryReady =
            hasExpiryEvent &&
            nextExpiry.expiryTime <= targetTime;


        if (!deliveryReady && !expiryReady)
        {
            break;
        }



        if (deliveryReady &&
            (!expiryReady ||
             eventHeap.peek().eventTime <= nextExpiry.expiryTime))
        {
            SimulationEvent event = eventHeap.pop();

            if (event.eventTime > simulationClock.getNow())
            {
                simulationClock.advanceBy(
                    event.eventTime - simulationClock.getNow());
            }

            Delivery *delivery = deliveryStore.find(event.deliveryID);
            if (delivery == nullptr)
            {
                continue;
            }

            if (event.eventType == PICKUP_EVENT)
            {
                if (delivery->status == DeliveryStatus::ASSIGNED)
                {
                    delivery->status = DeliveryStatus::PICKED_UP;
                    string logMsg = "Delivery " + delivery->deliveryID + " picked up.";
                    logEvent(logMsg);

                    string eventMsg = "[EVENT] Delivery " + delivery->deliveryID + " has been PICKED UP!";
                    producedEvents.push_back(eventMsg);
                }
            }
            else if (event.eventType == DELIVERY_EVENT)
            {
                if (delivery->status == DeliveryStatus::PICKED_UP)
                {
                    delivery->status = DeliveryStatus::DELIVERED;
                    totalKgDelivered += delivery->qty;

                    string logMsg = "Delivery " + delivery->deliveryID + " delivered.";
                    logEvent(logMsg);

                    Volunteer *volunteer = volunteerStore.find(delivery->volunteerID);
                    auto *receiverRecord = receiverStore.find(delivery->receiverID);

                    if (volunteer != nullptr && receiverRecord != nullptr)
                    {
                        volunteer->currentLocation = (*receiverRecord)->locationId;
                    }

                    string eventMsg = "[EVENT] Delivery " + delivery->deliveryID + " has been DELIVERED!";
                    producedEvents.push_back(eventMsg);

                    if (autoMatchEnabled)
                    {
                        WaitingPassResult passRes = runWaitingQueuePass("delivery " + delivery->deliveryID + " completed");
                        for (const auto &dTrace : passRes.deliveriesCreated)
                        {
                            producedEvents.push_back("[AUTO-MATCH] Created delivery " + dTrace.deliveryID +
                                                     " for donation " + dTrace.donationID + " (" +
                                                     formatKg(dTrace.qty) + " kg to " + dTrace.receiverID +
                                                     " by " + dTrace.volunteerID + ").");
                        }
                    }
                }
            }
        }
        else
        {

            donationExpiryHeap.pop();

            if (nextExpiry.expiryTime > simulationClock.getNow())
            {
                simulationClock.advanceBy(
                    nextExpiry.expiryTime - simulationClock.getNow());
            }

            FoodDonation *donation = donationStore.find(nextExpiry.donationID);

            if (donation != nullptr &&
                donation->remainingQty > 0 &&
                donation->status != DonationStatus::FULLY_ALLOCATED &&
                donation->status != DonationStatus::EXPIRED)
            {
                donation->status = DonationStatus::EXPIRED;
                totalKgWasted += donation->remainingQty;

                string logMsg = "Donation " + donation->donationID +
                                " expired. Wasted quantity: " +
                                formatKg(donation->remainingQty) + " kg.";
                logEvent(logMsg);

                string eventMsg = "[EXPIRY EVENT] Donation " + donation->donationID +
                                  " has EXPIRED! (Wasted: " +
                                  formatKg(donation->remainingQty) + " kg)";
                producedEvents.push_back(eventMsg);
            }
        }
    }


    int remainingMinutes = targetTime - simulationClock.getNow();
    if (remainingMinutes > 0)
    {
        simulationClock.advanceBy(remainingMinutes);
    }

    return producedEvents;
}


vector<string> advanceToNextEvent()
{
    vector<string> allEvents;

    while (true)
    {
        int nextTime = -1;

        if (!eventHeap.empty())
        {
            nextTime = eventHeap.peek().eventTime;
        }

        DonationHeapNode nextExpiry;
        if (donationExpiryHeap.peek(nextExpiry))
        {
            if (nextTime == -1 || nextExpiry.expiryTime < nextTime)
            {
                nextTime = nextExpiry.expiryTime;
            }
        }


        if (nextTime == -1)
        {
            break;
        }

        int targetTime = max(nextTime, simulationClock.getNow());
        vector<string> evs = processEventsUntil(targetTime);
        for (const auto &e : evs)
        {
            allEvents.push_back(e);
        }


        if (!allEvents.empty())
        {
            break;
        }


        if (eventHeap.empty() && donationExpiryHeap.empty())
        {
            break;
        }
    }

    return allEvents;
}






string trim(const string &s)
{
    size_t start = s.find_first_not_of(" \t\n\r");
    if (start == string::npos)
    {
        return "";
    }
    size_t end = s.find_last_not_of(" \t\n\r");
    return s.substr(start, end - start + 1);
}


string normalizeFoodType(const string &food)
{
    string s = trim(food);
    for (char &c : s)
    {
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    }
    return s;
}


bool isValidPhone(const string &phone)
{
    if (phone.length() != 10)
    {
        return false;
    }
    for (char c : phone)
    {
        if (c < '0' || c > '9')
        {
            return false;
        }
    }
    return true;
}


bool validLocation(const string &location)
{
    static const unordered_set<string> locations = {
        "L001", "L002", "L003", "L004", "L005",
        "L006", "L007", "L008", "L009", "L010"};

    return locations.find(location) != locations.end();
}





void seedDemoData()
{

    donorStore.clear();
    receiverStore.clear();
    volunteerStore.clear();
    donationStore.clear();
    deliveryStore.clear();

    eventLog.clear();
    eventHeap.clear();
    donationExpiryHeap.clear();
    waitingQueue.clear();
    autoMatchEnabled = false;


    totalKgDelivered = 0.0;
    totalKgWasted = 0.0;
    idGenerator = IDGenerator{};
    simulationClock = Clock{};


    locationGraph.clear();
    seedGraph();


    Donor d1{
        idGenerator.generateID("D"),
        "Demo Donor 1",
        "9876543210",
        "L001"};

    Donor d2{
        idGenerator.generateID("D"),
        "Demo Donor 2",
        "9876543211",
        "L003"};

    donorStore.insert(d1.donorID, d1);
    donorStore.insert(d2.donorID, d2);


    shared_ptr<Receiver> r1 =
        make_shared<NGO>(
            idGenerator.generateID("R"),
            "Helping Hands",
            "9876543212",
            "L002",
            normalizeFoodType("Rice"),
            4.0,
            NeedPriority::HIGH);

    shared_ptr<Receiver> r2 =
        make_shared<NGO>(
            idGenerator.generateID("R"),
            "Food Care",
            "9876543213",
            "L003",
            normalizeFoodType("Rice"),
            3.0,
            NeedPriority::NORMAL);

    receiverStore.insert(r1->receiverID, r1);
    receiverStore.insert(r2->receiverID, r2);


    Volunteer v1{
        idGenerator.generateID("V"),
        "Demo Volunteer 1",
        "9876543214",
        "L001",
        90};

    Volunteer v2{
        idGenerator.generateID("V"),
        "Demo Volunteer 2",
        "9876543215",
        "L004",
        0};

    volunteerStore.insert(v1.volunteerID, v1);
    volunteerStore.insert(v2.volunteerID, v2);


    FoodDonation f1;
    f1.donationID = idGenerator.generateID("F");
    f1.donorID = d1.donorID;
    f1.foodType = normalizeFoodType("Rice");
    f1.totalQty = 10.0;
    f1.remainingQty = 10.0;
    f1.expiryTime = simulationClock.getNow() + 300;
    f1.readyToEat = false;
    f1.status = DonationStatus::AVAILABLE;

    donationStore.insert(f1.donationID, f1);
    donationExpiryHeap.push(f1.expiryTime, f1.donationID);
}





json buildStateJson()
{
    json state;


    state["clock"] = {
        {"text", simulationClock.getFormattedTime()},
        {"minutes", simulationClock.getNow()}
    };


    vector<Delivery> deliveries = deliveryStore.getAll();
    int activeDeliveries = 0;
    for (const auto &d : deliveries)
    {
        if (d.status == DeliveryStatus::ASSIGNED || d.status == DeliveryStatus::PICKED_UP)
        {
            activeDeliveries++;
        }
    }


    state["stats"] = {
        {"totalDonations", donationStore.size()},
        {"totalReceivers", receiverStore.size()},
        {"totalVolunteers", volunteerStore.size()},
        {"totalDeliveries", deliveryStore.size()},
        {"totalKgDelivered", totalKgDelivered},
        {"totalKgWasted", totalKgWasted},
        {"activeDeliveries", activeDeliveries}
    };


    json donorsJson = json::array();
    vector<Donor> donors = donorStore.getAll();
    for (const auto &d : donors)
    {
        donorsJson.push_back({
            {"donorID", d.donorID},
            {"name", d.name},
            {"phone", d.phone},
            {"locationId", d.locationId}
        });
    }
    state["donors"] = donorsJson;


    json donationsJson = json::array();
    vector<FoodDonation> donations = donationStore.getAll();
    for (const auto &f : donations)
    {
        string statusStr = "UNKNOWN";
        switch (f.status)
        {
        case DonationStatus::AVAILABLE: statusStr = "AVAILABLE"; break;
        case DonationStatus::WAITING: statusStr = "WAITING"; break;
        case DonationStatus::PARTIALLY_ALLOCATED: statusStr = "PARTIALLY ALLOCATED"; break;
        case DonationStatus::FULLY_ALLOCATED: statusStr = "FULLY ALLOCATED"; break;
        case DonationStatus::EXPIRED: statusStr = "EXPIRED"; break;
        }

        donationsJson.push_back({
            {"donationID", f.donationID},
            {"donorID", f.donorID},
            {"foodType", f.foodType},
            {"totalQty", f.totalQty},
            {"remainingQty", f.remainingQty},
            {"expiryTime", f.expiryTime},
            {"expiryTimeFormatted", Clock::formatTime(f.expiryTime)},
            {"readyToEat", f.readyToEat},
            {"status", statusStr}
        });
    }
    state["donations"] = donationsJson;


    json receiversJson = json::array();
    vector<shared_ptr<Receiver>> receivers = receiverStore.getAll();
    for (const auto &r : receivers)
    {
        string priorityText = "Normal";
        switch (r->needPriority)
        {
        case NeedPriority::NORMAL: priorityText = "Normal"; break;
        case NeedPriority::HIGH: priorityText = "High"; break;
        case NeedPriority::EMERGENCY: priorityText = "Emergency"; break;
        }

        receiversJson.push_back({
            {"receiverID", r->receiverID},
            {"name", r->name},
            {"phone", r->phone},
            {"locationId", r->locationId},
            {"foodType", r->foodType},
            {"requiredQty", r->requiredQty},
            {"remainingNeedQty", r->remainingNeedQty},
            {"needPriority", static_cast<int>(r->needPriority)},
            {"needPriorityText", priorityText},
            {"receiverType", r->getReceiverType()}
        });
    }
    state["receivers"] = receiversJson;


    json volunteersJson = json::array();
    vector<Volunteer> volunteers = volunteerStore.getAll();
    for (const auto &v : volunteers)
    {
        volunteersJson.push_back({
            {"volunteerID", v.volunteerID},
            {"name", v.name},
            {"phone", v.phone},
            {"currentLocation", v.currentLocation},
            {"freeAt", v.freeAt},
            {"freeAtFormatted", Clock::formatTime(v.freeAt)},
            {"isAvailable", v.freeAt <= simulationClock.getNow()}
        });
    }
    state["volunteers"] = volunteersJson;


    json deliveriesJson = json::array();
    for (const auto &d : deliveries)
    {
        deliveriesJson.push_back({
            {"deliveryID", d.deliveryID},
            {"donationID", d.donationID},
            {"receiverID", d.receiverID},
            {"volunteerID", d.volunteerID},
            {"qty", d.qty},
            {"status", getDeliveryStatusName(d.status)},
            {"pickupTime", d.pickupTime},
            {"pickupTimeFormatted", Clock::formatTime(d.pickupTime)},
            {"completionTime", d.completionTime},
            {"completionTimeFormatted", Clock::formatTime(d.completionTime)}
        });
    }
    state["deliveries"] = deliveriesJson;


    state["validLocations"] = json::array({
        "L001", "L002", "L003", "L004", "L005",
        "L006", "L007", "L008", "L009", "L010"
    });


    state["settings"] = {
        {"autoMatch", autoMatchEnabled}
    };

    json waitingJson = json::array();
    vector<string> queueIds = waitingQueue.toVector();
    for (size_t i = 0; i < queueIds.size(); ++i)
    {
        FoodDonation *d = donationStore.find(queueIds[i]);
        if (d == nullptr)
        {
            continue;
        }
        bool isExpired = (d->status == DonationStatus::EXPIRED || d->expiryTime <= simulationClock.getNow());
        bool isFull = (d->status == DonationStatus::FULLY_ALLOCATED || d->remainingQty <= 0.000001);
        waitingJson.push_back({
            {"position", i + 1},
            {"donationID", d->donationID},
            {"donorID", d->donorID},
            {"foodType", d->foodType},
            {"totalQty", d->totalQty},
            {"remainingQty", d->remainingQty},
            {"expiryTime", d->expiryTime},
            {"expiryFormatted", Clock::formatTime(d->expiryTime)},
            {"readyToEat", d->readyToEat},
            {"status", getDonationStatusName(d->status)},
            {"isStale", isExpired || isFull}
        });
    }
    state["waitingQueue"] = waitingJson;

    return state;
}





void startServer(int port = 8080)
{
    httplib::Server svr;


    svr.set_mount_point("/", "./web");


    svr.set_default_headers({
        {"Access-Control-Allow-Origin", "*"},
        {"Access-Control-Allow-Methods", "GET, POST, OPTIONS"},
        {"Access-Control-Allow-Headers", "Content-Type"}
    });


    svr.Options(".*", [](const httplib::Request &, httplib::Response &res) {
        res.status = 200;
    });



    svr.Get("/api/state", [](const httplib::Request &, httplib::Response &res) {
        std::lock_guard<std::mutex> lock(g_appMutex);
        json state = buildStateJson();
        res.set_content(state.dump(2), "application/json");
    });



    svr.Post("/api/advance", [](const httplib::Request &req, httplib::Response &res) {
        std::lock_guard<std::mutex> lock(g_appMutex);

        json body;
        try {
            body = json::parse(req.body);
        } catch (...) {
            res.status = 400;
            res.set_content(json{{"error", "Invalid JSON body."}}.dump(), "application/json");
            return;
        }

        if (!body.contains("minutes") || !body["minutes"].is_number_integer()) {
            res.status = 400;
            res.set_content(json{{"error", "Missing or invalid 'minutes' field. Integer required."}}.dump(), "application/json");
            return;
        }

        int minutes = body["minutes"].get<int>();
        if (minutes <= 0) {
            res.status = 400;
            res.set_content(json{{"error", "Minutes must be a positive integer."}}.dump(), "application/json");
            return;
        }

        int targetTime = simulationClock.getNow() + minutes;
        vector<string> events = processEventsUntil(targetTime);

        json response = {
            {"success", true},
            {"events", events},
            {"clock", {
                {"text", simulationClock.getFormattedTime()},
                {"minutes", simulationClock.getNow()}
            }}
        };
        res.set_content(response.dump(2), "application/json");
    });



    svr.Post("/api/advance-next-event", [](const httplib::Request &, httplib::Response &res) {
        std::lock_guard<std::mutex> lock(g_appMutex);

        if (eventHeap.empty() && donationExpiryHeap.empty()) {
            res.status = 400;
            res.set_content(json{{"error", "No upcoming events scheduled in the simulation."}}.dump(), "application/json");
            return;
        }

        vector<string> events = advanceToNextEvent();

        json response = {
            {"success", true},
            {"events", events},
            {"clock", {
                {"text", simulationClock.getFormattedTime()},
                {"minutes", simulationClock.getNow()}
            }}
        };
        res.set_content(response.dump(2), "application/json");
    });



    svr.Get("/api/log", [](const httplib::Request &, httplib::Response &res) {
        std::lock_guard<std::mutex> lock(g_appMutex);
        json response = {
            {"log", eventLog}
        };
        res.set_content(response.dump(2), "application/json");
    });



    svr.Post("/api/reset-demo", [](const httplib::Request &, httplib::Response &res) {
        std::lock_guard<std::mutex> lock(g_appMutex);
        seedDemoData();
        json response = {
            {"success", true},
            {"message", "Demo data reset successfully."},
            {"clock", {
                {"text", simulationClock.getFormattedTime()},
                {"minutes", simulationClock.getNow()}
            }}
        };
        res.set_content(response.dump(2), "application/json");
    });



    svr.Post("/api/donors", [](const httplib::Request &req, httplib::Response &res) {
        std::lock_guard<std::mutex> lock(g_appMutex);

        json body;
        try {
            body = json::parse(req.body);
        } catch (...) {
            res.status = 400;
            res.set_content(json{{"error", "Malformed JSON body."}}.dump(), "application/json");
            return;
        }

        if (!body.is_object()) {
            res.status = 400;
            res.set_content(json{{"error", "Request body must be a JSON object."}}.dump(), "application/json");
            return;
        }

        try {

            if (!body.contains("name") || !body["name"].is_string()) {
                res.status = 400;
                res.set_content(json{{"error", "Field 'name' is required and must be text."}}.dump(), "application/json");
                return;
            }
            string name = trim(body["name"].get<string>());
            if (name.empty()) {
                res.status = 400;
                res.set_content(json{{"error", "Donor name cannot be empty."}}.dump(), "application/json");
                return;
            }
            if (name.length() > 50) {
                res.status = 400;
                res.set_content(json{{"error", "Donor name must be at most 50 characters."}}.dump(), "application/json");
                return;
            }


            if (!body.contains("phone") || !body["phone"].is_string()) {
                res.status = 400;
                res.set_content(json{{"error", "Field 'phone' is required and must be text."}}.dump(), "application/json");
                return;
            }
            string phone = trim(body["phone"].get<string>());
            if (!isValidPhone(phone)) {
                res.status = 400;
                res.set_content(json{{"error", "Phone number must be exactly 10 digits."}}.dump(), "application/json");
                return;
            }


            string loc = "";
            if (body.contains("locationId") && body["locationId"].is_string()) {
                loc = trim(body["locationId"].get<string>());
            } else if (body.contains("location") && body["location"].is_string()) {
                loc = trim(body["location"].get<string>());
            } else {
                res.status = 400;
                res.set_content(json{{"error", "Location field is required and must be text."}}.dump(), "application/json");
                return;
            }

            if (!validLocation(loc)) {
                res.status = 400;
                res.set_content(json{{"error", "Location must be one of L001 to L010."}}.dump(), "application/json");
                return;
            }


            Donor d;
            d.donorID = idGenerator.generateID("D");
            d.name = name;
            d.phone = phone;
            d.locationId = loc;


            if (!donorStore.insert(d.donorID, d)) {
                res.status = 400;
                res.set_content(json{{"error", "Failed to store donor record in database."}}.dump(), "application/json");
                return;
            }

            json result = {
                {"donorID", d.donorID},
                {"name", d.name},
                {"phone", d.phone},
                {"locationId", d.locationId}
            };
            res.status = 200;
            res.set_content(result.dump(2), "application/json");
        } catch (const std::exception &e) {
            res.status = 400;
            res.set_content(json{{"error", string("Validation error: ") + e.what()}}.dump(), "application/json");
        } catch (...) {
            res.status = 400;
            res.set_content(json{{"error", "An unexpected error occurred while registering donor."}}.dump(), "application/json");
        }
    });



    svr.Post("/api/receivers", [](const httplib::Request &req, httplib::Response &res) {
        std::lock_guard<std::mutex> lock(g_appMutex);

        json body;
        try {
            body = json::parse(req.body);
        } catch (...) {
            res.status = 400;
            res.set_content(json{{"error", "Malformed JSON body."}}.dump(), "application/json");
            return;
        }

        if (!body.is_object()) {
            res.status = 400;
            res.set_content(json{{"error", "Request body must be a JSON object."}}.dump(), "application/json");
            return;
        }

        try {

            string type = "";
            if (body.contains("receiverType") && body["receiverType"].is_string()) {
                type = trim(body["receiverType"].get<string>());
            } else if (body.contains("type") && body["type"].is_string()) {
                type = trim(body["type"].get<string>());
            } else {
                res.status = 400;
                res.set_content(json{{"error", "Receiver type is required and must be text."}}.dump(), "application/json");
                return;
            }

            if (type != "NGO" && type != "Community Kitchen" && type != "Street Spot") {
                res.status = 400;
                res.set_content(json{{"error", "Receiver type must be one of: 'NGO', 'Community Kitchen', or 'Street Spot'."}}.dump(), "application/json");
                return;
            }


            if (!body.contains("name") || !body["name"].is_string()) {
                res.status = 400;
                res.set_content(json{{"error", "Field 'name' is required and must be text."}}.dump(), "application/json");
                return;
            }
            string name = trim(body["name"].get<string>());
            if (name.empty()) {
                res.status = 400;
                res.set_content(json{{"error", "Receiver name cannot be empty."}}.dump(), "application/json");
                return;
            }
            if (name.length() > 50) {
                res.status = 400;
                res.set_content(json{{"error", "Receiver name must be at most 50 characters."}}.dump(), "application/json");
                return;
            }


            if (!body.contains("phone") || !body["phone"].is_string()) {
                res.status = 400;
                res.set_content(json{{"error", "Field 'phone' is required and must be text."}}.dump(), "application/json");
                return;
            }
            string phone = trim(body["phone"].get<string>());
            if (!isValidPhone(phone)) {
                res.status = 400;
                res.set_content(json{{"error", "Phone number must be exactly 10 digits."}}.dump(), "application/json");
                return;
            }


            string loc = "";
            if (body.contains("locationId") && body["locationId"].is_string()) {
                loc = trim(body["locationId"].get<string>());
            } else if (body.contains("location") && body["location"].is_string()) {
                loc = trim(body["location"].get<string>());
            } else {
                res.status = 400;
                res.set_content(json{{"error", "Location field is required and must be text."}}.dump(), "application/json");
                return;
            }

            if (!validLocation(loc)) {
                res.status = 400;
                res.set_content(json{{"error", "Location must be one of L001 to L010."}}.dump(), "application/json");
                return;
            }


            if (!body.contains("foodType") || !body["foodType"].is_string()) {
                res.status = 400;
                res.set_content(json{{"error", "Field 'foodType' is required and must be text."}}.dump(), "application/json");
                return;
            }
            string foodType = normalizeFoodType(body["foodType"].get<string>());
            if (foodType.empty()) {
                res.status = 400;
                res.set_content(json{{"error", "Food type cannot be empty."}}.dump(), "application/json");
                return;
            }


            double qty = 0.0;
            if (body.contains("requiredQty") && body["requiredQty"].is_number()) {
                qty = body["requiredQty"].get<double>();
            } else if (body.contains("quantity") && body["quantity"].is_number()) {
                qty = body["quantity"].get<double>();
            } else {
                res.status = 400;
                res.set_content(json{{"error", "Quantity field 'requiredQty' is required and must be a number."}}.dump(), "application/json");
                return;
            }

            if (qty < MIN_FOOD_QTY) {
                res.status = 400;
                res.set_content(json{{"error", "Quantity must be at least 2 kg."}}.dump(), "application/json");
                return;
            }


            int prioVal = 0;
            if (body.contains("needPriority") && body["needPriority"].is_number_integer()) {
                prioVal = body["needPriority"].get<int>();
            } else if (body.contains("priority") && body["priority"].is_number_integer()) {
                prioVal = body["priority"].get<int>();
            } else {
                res.status = 400;
                res.set_content(json{{"error", "Priority field 'priority' is required and must be an integer between 1 and 3."}}.dump(), "application/json");
                return;
            }

            if (prioVal < 1 || prioVal > 3) {
                res.status = 400;
                res.set_content(json{{"error", "Receiver priority must be between 1 and 3 (1 = Normal, 2 = High, 3 = Emergency)."}}.dump(), "application/json");
                return;
            }
            NeedPriority priority = static_cast<NeedPriority>(prioVal);


            string id = idGenerator.generateID("R");
            shared_ptr<Receiver> receiver;


            if (type == "NGO") {
                receiver = make_shared<NGO>(id, name, phone, loc, foodType, qty, priority);
            } else if (type == "Community Kitchen") {
                receiver = make_shared<CommunityKitchen>(id, name, phone, loc, foodType, qty, priority);
            } else if (type == "Street Spot") {
                receiver = make_shared<StreetSpot>(id, name, phone, loc, foodType, qty, priority);
            }


            if (!receiverStore.insert(receiver->receiverID, receiver)) {
                res.status = 400;
                res.set_content(json{{"error", "Failed to store receiver record in database."}}.dump(), "application/json");
                return;
            }

            if (autoMatchEnabled) {
                runWaitingQueuePass("new receiver " + receiver->receiverID + " registered");
            }

            string prioText = (priority == NeedPriority::EMERGENCY ? "Emergency" : (priority == NeedPriority::HIGH ? "High" : "Normal"));
            json result = {
                {"receiverID", receiver->receiverID},
                {"name", receiver->name},
                {"phone", receiver->phone},
                {"locationId", receiver->locationId},
                {"foodType", receiver->foodType},
                {"requiredQty", receiver->requiredQty},
                {"remainingNeedQty", receiver->remainingNeedQty},
                {"needPriority", static_cast<int>(receiver->needPriority)},
                {"needPriorityText", prioText},
                {"receiverType", receiver->getReceiverType()}
            };
            res.status = 200;
            res.set_content(result.dump(2), "application/json");
        } catch (const std::exception &e) {
            res.status = 400;
            res.set_content(json{{"error", string("Validation error: ") + e.what()}}.dump(), "application/json");
        } catch (...) {
            res.status = 400;
            res.set_content(json{{"error", "An unexpected error occurred while registering receiver."}}.dump(), "application/json");
        }
    });



    svr.Post("/api/volunteers", [](const httplib::Request &req, httplib::Response &res) {
        std::lock_guard<std::mutex> lock(g_appMutex);

        json body;
        try {
            body = json::parse(req.body);
        } catch (...) {
            res.status = 400;
            res.set_content(json{{"error", "Malformed JSON body."}}.dump(), "application/json");
            return;
        }

        if (!body.is_object()) {
            res.status = 400;
            res.set_content(json{{"error", "Request body must be a JSON object."}}.dump(), "application/json");
            return;
        }

        try {

            if (!body.contains("name") || !body["name"].is_string()) {
                res.status = 400;
                res.set_content(json{{"error", "Field 'name' is required and must be text."}}.dump(), "application/json");
                return;
            }
            string name = trim(body["name"].get<string>());
            if (name.empty()) {
                res.status = 400;
                res.set_content(json{{"error", "Volunteer name cannot be empty."}}.dump(), "application/json");
                return;
            }
            if (name.length() > 50) {
                res.status = 400;
                res.set_content(json{{"error", "Volunteer name must be at most 50 characters."}}.dump(), "application/json");
                return;
            }


            if (!body.contains("phone") || !body["phone"].is_string()) {
                res.status = 400;
                res.set_content(json{{"error", "Field 'phone' is required and must be text."}}.dump(), "application/json");
                return;
            }
            string phone = trim(body["phone"].get<string>());
            if (!isValidPhone(phone)) {
                res.status = 400;
                res.set_content(json{{"error", "Phone number must be exactly 10 digits."}}.dump(), "application/json");
                return;
            }


            string loc = "";
            if (body.contains("locationId") && body["locationId"].is_string()) {
                loc = trim(body["locationId"].get<string>());
            } else if (body.contains("currentLocation") && body["currentLocation"].is_string()) {
                loc = trim(body["currentLocation"].get<string>());
            } else if (body.contains("location") && body["location"].is_string()) {
                loc = trim(body["location"].get<string>());
            } else {
                res.status = 400;
                res.set_content(json{{"error", "Starting location field is required and must be text."}}.dump(), "application/json");
                return;
            }

            if (!validLocation(loc)) {
                res.status = 400;
                res.set_content(json{{"error", "Location must be one of L001 to L010."}}.dump(), "application/json");
                return;
            }


            Volunteer v;
            v.volunteerID = idGenerator.generateID("V");
            v.name = name;
            v.phone = phone;
            v.currentLocation = loc;
            v.freeAt = 0;


            if (!volunteerStore.insert(v.volunteerID, v)) {
                res.status = 400;
                res.set_content(json{{"error", "Failed to store volunteer record in database."}}.dump(), "application/json");
                return;
            }

            if (autoMatchEnabled) {
                runWaitingQueuePass("new volunteer " + v.volunteerID + " registered");
            }

            json result = {
                {"volunteerID", v.volunteerID},
                {"name", v.name},
                {"phone", v.phone},
                {"currentLocation", v.currentLocation},
                {"freeAt", v.freeAt},
                {"freeAtFormatted", Clock::formatTime(v.freeAt)},
                {"isAvailable", true}
            };
            res.status = 200;
            res.set_content(result.dump(2), "application/json");
        } catch (const std::exception &e) {
            res.status = 400;
            res.set_content(json{{"error", string("Validation error: ") + e.what()}}.dump(), "application/json");
        } catch (...) {
            res.status = 400;
            res.set_content(json{{"error", "An unexpected error occurred while registering volunteer."}}.dump(), "application/json");
        }
    });



    svr.Post("/api/donations", [](const httplib::Request &req, httplib::Response &res) {
        std::lock_guard<std::mutex> lock(g_appMutex);

        json body;
        try {
            body = json::parse(req.body);
        } catch (...) {
            res.status = 400;
            res.set_content(json{{"error", "Malformed JSON body."}}.dump(), "application/json");
            return;
        }

        if (!body.is_object()) {
            res.status = 400;
            res.set_content(json{{"error", "Request body must be a JSON object."}}.dump(), "application/json");
            return;
        }

        try {

            if (!body.contains("donorID") || !body["donorID"].is_string()) {
                res.status = 400;
                res.set_content(json{{"error", "Field 'donorID' is required and must be text."}}.dump(), "application/json");
                return;
            }
            string donorID = trim(body["donorID"].get<string>());
            if (!donorStore.contains(donorID)) {
                res.status = 400;
                res.set_content(json{{"error", "Donor ID '" + donorID + "' does not exist. Please select or register a valid donor first."}}.dump(), "application/json");
                return;
            }


            if (!body.contains("foodType") || !body["foodType"].is_string()) {
                res.status = 400;
                res.set_content(json{{"error", "Field 'foodType' is required and must be text."}}.dump(), "application/json");
                return;
            }
            string foodType = normalizeFoodType(body["foodType"].get<string>());
            if (foodType.empty()) {
                res.status = 400;
                res.set_content(json{{"error", "Food type cannot be empty."}}.dump(), "application/json");
                return;
            }


            double qty = 0.0;
            if (body.contains("totalQty") && body["totalQty"].is_number()) {
                qty = body["totalQty"].get<double>();
            } else if (body.contains("quantity") && body["quantity"].is_number()) {
                qty = body["quantity"].get<double>();
            } else {
                res.status = 400;
                res.set_content(json{{"error", "Quantity field 'quantity' is required and must be a number."}}.dump(), "application/json");
                return;
            }

            if (qty < MIN_FOOD_QTY) {
                res.status = 400;
                res.set_content(json{{"error", "Quantity must be at least 2 kg."}}.dump(), "application/json");
                return;
            }


            if (!body.contains("expiryMinutes") || !body["expiryMinutes"].is_number_integer()) {
                res.status = 400;
                res.set_content(json{{"error", "Field 'expiryMinutes' is required and must be an integer."}}.dump(), "application/json");
                return;
            }
            int expiryMinutes = body["expiryMinutes"].get<int>();
            if (expiryMinutes <= 0) {
                res.status = 400;
                res.set_content(json{{"error", "Expiry minutes must be greater than 0."}}.dump(), "application/json");
                return;
            }


            if (!body.contains("readyToEat") || !body["readyToEat"].is_boolean()) {
                res.status = 400;
                res.set_content(json{{"error", "Field 'readyToEat' is required and must be a boolean (true or false)."}}.dump(), "application/json");
                return;
            }
            bool readyToEat = body["readyToEat"].get<bool>();


            FoodDonation f;
            f.donationID = idGenerator.generateID("F");
            f.donorID = donorID;
            f.foodType = foodType;
            f.totalQty = qty;
            f.remainingQty = qty;
            f.expiryTime = simulationClock.getNow() + expiryMinutes;
            f.readyToEat = readyToEat;
            f.status = DonationStatus::AVAILABLE;


            if (!donationStore.insert(f.donationID, f)) {
                res.status = 400;
                res.set_content(json{{"error", "Failed to store food donation in database."}}.dump(), "application/json");
                return;
            }


            donationExpiryHeap.push(f.expiryTime, f.donationID);

            if (autoMatchEnabled) {


                allocateDonationById(f.donationID);
                runWaitingQueuePass("new donation " + f.donationID + " registered");
                FoodDonation *updatedF = donationStore.find(f.donationID);
                if (updatedF != nullptr) {
                    f = *updatedF;
                }
            }

            json result = {
                {"donationID", f.donationID},
                {"donorID", f.donorID},
                {"foodType", f.foodType},
                {"totalQty", f.totalQty},
                {"remainingQty", f.remainingQty},
                {"expiryTime", f.expiryTime},
                {"expiryTimeFormatted", Clock::formatTime(f.expiryTime)},
                {"readyToEat", f.readyToEat},
                {"status", "AVAILABLE"}
            };
            res.status = 200;
            res.set_content(result.dump(2), "application/json");
        } catch (const std::exception &e) {
            res.status = 400;
            res.set_content(json{{"error", string("Validation error: ") + e.what()}}.dump(), "application/json");
        } catch (...) {
            res.status = 400;
            res.set_content(json{{"error", "An unexpected error occurred while registering donation."}}.dump(), "application/json");
        }
    });



    svr.Post("/api/allocate", [](const httplib::Request &req, httplib::Response &res) {
        std::lock_guard<std::mutex> lock(g_appMutex);

        string requestedDonationID = "";
        string trimmedBody = trim(req.body);

        if (!trimmedBody.empty()) {
            json body;
            try {
                body = json::parse(trimmedBody);
            } catch (...) {
                res.status = 400;
                res.set_content(json{{"error", "Malformed JSON body."}}.dump(), "application/json");
                return;
            }

            if (!body.is_object()) {
                res.status = 400;
                res.set_content(json{{"error", "Request body must be a JSON object."}}.dump(), "application/json");
                return;
            }

            if (body.contains("donationID") && !body["donationID"].is_null()) {
                if (!body["donationID"].is_string()) {
                    res.status = 400;
                    res.set_content(json{{"error", "Field 'donationID' must be a string."}}.dump(), "application/json");
                    return;
                }
                requestedDonationID = trim(body["donationID"].get<string>());
            }
        }

        AllocationResult allocResult = requestedDonationID.empty()
            ? allocateMostUrgentDonation()
            : allocateDonationById(requestedDonationID);

        json deliveriesJson = json::array();
        for (const auto &d : allocResult.deliveriesCreated) {
            deliveriesJson.push_back({
                {"deliveryID", d.deliveryID},
                {"donationID", d.donationID},
                {"receiverID", d.receiverID},
                {"receiverName", d.receiverName},
                {"volunteerID", d.volunteerID},
                {"qty", d.qty},
                {"pickupTime", d.pickupTime},
                {"pickupTimeFormatted", d.pickupTimeFormatted},
                {"completionTime", d.completionTime},
                {"completionTimeFormatted", d.completionTimeFormatted}
            });
        }

        json roundsJson = json::array();
        for (const auto &r : allocResult.rounds) {
            json candidatesJson = json::array();
            for (const auto &c : r.candidates) {
                candidatesJson.push_back({
                    {"receiverID", c.receiverID},
                    {"receiverName", c.receiverName},
                    {"receiverType", c.receiverType},
                    {"locationId", c.locationId},
                    {"distanceKm", c.distanceKm},
                    {"volunteerID", c.volunteerID},
                    {"travelMinutes", c.travelMinutes},
                    {"score", {
                        {"priority", c.score.priorityScore},
                        {"quantityFit", c.score.quantityFit},
                        {"closeness", c.score.closenessScore},
                        {"final", c.score.finalScore}
                    }}
                });
            }

            json skippedJson = json::array();
            for (const auto &s : r.skipped) {
                skippedJson.push_back({
                    {"receiverID", s.receiverID},
                    {"receiverName", s.receiverName},
                    {"receiverType", s.receiverType},
                    {"reason", s.reason}
                });
            }

            json deliveryObj = nullptr;
            if (r.delivery.created) {
                deliveryObj = {
                    {"deliveryID", r.delivery.deliveryID},
                    {"donationID", r.delivery.donationID},
                    {"receiverID", r.delivery.receiverID},
                    {"receiverName", r.delivery.receiverName},
                    {"volunteerID", r.delivery.volunteerID},
                    {"qty", r.delivery.qty},
                    {"pickupTime", r.delivery.pickupTime},
                    {"pickupTimeFormatted", r.delivery.pickupTimeFormatted},
                    {"completionTime", r.delivery.completionTime},
                    {"completionTimeFormatted", r.delivery.completionTimeFormatted}
                };
            }

            roundsJson.push_back({
                {"round", r.roundNumber},
                {"remainingDonationQty", r.remainingDonationQty},
                {"candidates", candidatesJson},
                {"skipped", skippedJson},
                {"selectedReceiverID", r.selectedReceiverID},
                {"selectedReceiverName", r.selectedReceiverName},
                {"selectedScore", r.selectedScore},
                {"winnerReceiverID", r.selectedReceiverID},
                {"winnerReceiverName", r.selectedReceiverName},
                {"winnerScore", r.selectedScore},
                {"delivery", deliveryObj},
                {"note", r.note}
            });
        }

        json response = {
            {"success", true},
            {"eligible", allocResult.eligible},
            {"message", allocResult.message},
            {"donationID", allocResult.donationID},
            {"donorID", allocResult.donorID},
            {"foodType", allocResult.foodType},
            {"initialQty", allocResult.initialQty},
            {"leftoverKg", allocResult.leftoverQty},
            {"status", allocResult.status},
            {"deliveriesCreated", deliveriesJson},
            {"rounds", roundsJson}
        };

        res.status = 200;
        res.set_content(response.dump(2), "application/json");
    });



    svr.Get("/api/distance", [](const httplib::Request &req, httplib::Response &res) {
        std::lock_guard<std::mutex> lock(g_appMutex);

        if (!req.has_param("from") || !req.has_param("to")) {
            res.status = 400;
            res.set_content(json{{"error", "Query parameters 'from' and 'to' are required."}}.dump(), "application/json");
            return;
        }

        string from = trim(req.get_param_value("from"));
        string to = trim(req.get_param_value("to"));

        if (!validLocation(from) || !validLocation(to)) {
            res.status = 400;
            res.set_content(json{{"error", "Both 'from' and 'to' must be valid locations (L001-L010)."}}.dump(), "application/json");
            return;
        }

        LocationGraph::PathResult pathResult = locationGraph.shortestPath(from, to);
        if (pathResult.distance < 0) {
            res.status = 400;
            res.set_content(json{{"error", "No route found between " + from + " and " + to + "."}}.dump(), "application/json");
            return;
        }

        int travelMinutes = calculateTravelTime(pathResult.distance);
        json response = {
            {"from", from},
            {"to", to},
            {"distance", pathResult.distance},
            {"travelMinutes", travelMinutes},
            {"path", pathResult.path}
        };
        res.status = 200;
        res.set_content(response.dump(2), "application/json");
    });



    svr.Get("/api/graph", [](const httplib::Request &, httplib::Response &res) {
        std::lock_guard<std::mutex> lock(g_appMutex);

        vector<string> nodes = locationGraph.getNodes();
        vector<LocationGraph::GraphEdge> edges = locationGraph.getUndirectedEdges();

        json edgesJson = json::array();
        for (const auto &e : edges) {
            edgesJson.push_back({
                {"from", e.from},
                {"to", e.to},
                {"distance", e.distance}
            });
        }

        json response = {
            {"nodes", nodes},
            {"edges", edgesJson}
        };
        res.status = 200;
        res.set_content(response.dump(2), "application/json");
    });

    svr.Post("/api/settings", [](const httplib::Request &req, httplib::Response &res) {
        std::lock_guard<std::mutex> lock(g_appMutex);

        json body;
        try {
            body = json::parse(req.body);
        } catch (...) {
            res.status = 400;
            res.set_content(json{{"error", "Malformed JSON body."}}.dump(), "application/json");
            return;
        }

        if (!body.is_object() || !body.contains("autoMatch") || !body["autoMatch"].is_boolean()) {
            res.status = 400;
            res.set_content(json{{"error", "Field 'autoMatch' is required and must be a boolean."}}.dump(), "application/json");
            return;
        }

        autoMatchEnabled = body["autoMatch"].get<bool>();
        logEvent(string("Auto-match setting turned ") + (autoMatchEnabled ? "ON." : "OFF."));

        res.status = 200;
        res.set_content(json{
            {"success", true},
            {"settings", {{"autoMatch", autoMatchEnabled}}}
        }.dump(2), "application/json");
    });



    svr.Post("/api/retry-waiting", [](const httplib::Request &, httplib::Response &res) {
        std::lock_guard<std::mutex> lock(g_appMutex);

        WaitingPassResult pass = runWaitingQueuePass("manual retry");
        json deliveriesJson = json::array();
        for (const auto &d : pass.deliveriesCreated) {
            deliveriesJson.push_back({
                {"deliveryID", d.deliveryID},
                {"donationID", d.donationID},
                {"receiverID", d.receiverID},
                {"receiverName", d.receiverName},
                {"volunteerID", d.volunteerID},
                {"qty", d.qty},
                {"pickupTime", d.pickupTime},
                {"pickupTimeFormatted", d.pickupTimeFormatted},
                {"completionTime", d.completionTime},
                {"completionTimeFormatted", d.completionTimeFormatted}
            });
        }

        string msg = "Checked " + to_string(pass.checkedCount) + " waiting donation(s); created " +
                     to_string(pass.deliveriesCreated.size()) + " delivery(s).";

        res.status = 200;
        res.set_content(json{
            {"success", true},
            {"checkedCount", pass.checkedCount},
            {"droppedCount", pass.droppedCount},
            {"queueSize", waitingQueue.size()},
            {"deliveriesCreated", deliveriesJson},
            {"message", msg}
        }.dump(2), "application/json");
    });

    cout << "\n============================================\n";
    cout << " SMART FOOD REDISTRIBUTION SERVER\n";
    cout << " Listening on http://127.0.0.1:" << port << "\n";
    cout << " Endpoints available:\n";
    cout << "   GET  /api/state\n";
    cout << "   POST /api/advance {minutes}\n";
    cout << "   POST /api/advance-next-event\n";
    cout << "   GET  /api/log\n";
    cout << "   POST /api/reset-demo\n";
    cout << "   POST /api/donors\n";
    cout << "   POST /api/receivers\n";
    cout << "   POST /api/volunteers\n";
    cout << "   POST /api/donations\n";
    cout << "   POST /api/allocate\n";
    cout << "   POST /api/settings\n";
    cout << "   POST /api/retry-waiting\n";
    cout << "   GET  /api/distance?from=L001&to=L003\n";
    cout << "   GET  /api/graph\n";
    cout << " Press Ctrl+C to stop.\n";
    cout << "============================================\n";

    svr.listen("127.0.0.1", port);
}





int readInt(string message)
{
    while (true)
    {
        cout << message;
        string input;
        getline(cin, input);

        stringstream ss(input);
        int value;
        char extra;

        if (ss >> value && !(ss >> extra))
        {
            return value;
        }

        cout << "Invalid input. Enter a whole number.\n";
    }
}

double readPositiveDouble(string message)
{
    while (true)
    {
        cout << message;
        string input;
        getline(cin, input);

        stringstream ss(input);
        double value;
        char extra;

        if (ss >> value &&
            !(ss >> extra) &&
            value >= MIN_FOOD_QTY)
        {
            return value;
        }

        cout << "Enter a valid quantity greater than or equal to " << MIN_FOOD_QTY << ".\n";
    }
}

string readNonEmpty(string message)
{
    while (true)
    {
        cout << message;
        string value;
        getline(cin, value);

        if (!value.empty())
        {
            return value;
        }

        cout << "This field cannot be empty.\n";
    }
}

string readPhone()
{
    while (true)
    {
        string phone = readNonEmpty("Enter 10-digit phone number: ");
        bool valid = phone.length() == 10;

        for (char c : phone)
        {
            if (c < '0' || c > '9')
            {
                valid = false;
                break;
            }
        }

        if (valid)
        {
            return phone;
        }

        cout << "Invalid phone number.\n";
    }
}

string readLocation()
{
    while (true)
    {
        string location = readNonEmpty("Enter location ID (L001-L010): ");
        if (validLocation(location))
        {
            return location;
        }

        cout << "Invalid location ID.\n";
    }
}

void testShortestDistance()
{
    cout << "\n--- SHORTEST DISTANCE TEST ---\n";
    string source = readLocation();
    string destination = readLocation();

    double distance = locationGraph.shortestDistance(source, destination);

    if (distance < 0)
    {
        cout << "No route found between these locations.\n";
    }
    else
    {
        cout << "Shortest distance: " << distance << " km\n";
    }
}

void testTravelTime()
{
    cout << "\n--- VOLUNTEER TRAVEL TIME ---\n";
    cout << "Enter volunteer starting location:\n";
    string source = readLocation();

    cout << "Enter destination location:\n";
    string destination = readLocation();

    double distance = locationGraph.shortestDistance(source, destination);

    if (distance < 0)
    {
        cout << "No route found between these locations.\n";
        return;
    }

    int travelTime = calculateTravelTime(distance);
    cout << "\nShortest Distance: " << distance << " km\n";
    cout << "Estimated Travel Time: " << travelTime << " minutes\n";
}

void testVolunteerFeasibility()
{
    cout << "\n--- VOLUNTEER FEASIBILITY TEST ---\n";

    string donationID = readNonEmpty("Enter Donation ID: ");
    FoodDonation *donation = donationStore.find(donationID);

    if (donation == nullptr)
    {
        cout << "Donation not found!\n";
        return;
    }

    string receiverID = readNonEmpty("Enter Receiver ID: ");
    shared_ptr<Receiver> *receiverPtr = receiverStore.find(receiverID);

    if (receiverPtr == nullptr)
    {
        cout << "Receiver not found!\n";
        return;
    }

    int totalTravelTime = 0;
    string failureReason = "";
    string volunteerID = findFeasibleVolunteer(
        *donation,
        **receiverPtr,
        totalTravelTime,
        failureReason);

    if (volunteerID.empty())
    {
        cout << "\n" << failureReason << "\n";
        return;
    }

    cout << "\nSuitable volunteer found!\n";
    cout << "Volunteer ID: " << volunteerID << "\n";
    cout << "Total Travel Time: " << totalTravelTime << " minutes\n";
    cout << "Delivery can finish before food expiry.\n";
}

void allocateDonation()
{
    cout << "\n--- FOOD DONATION ALLOCATION ---\n";

    string donationID = readNonEmpty("Enter Donation ID: ");
    FoodDonation *donation = donationStore.find(donationID);

    if (!donation)
    {
        cout << "Donation not found!\n";
        return;
    }

    if (simulationClock.getNow() >= donation->expiryTime || donation->status == DonationStatus::EXPIRED)
    {
        donation->status = DonationStatus::EXPIRED;
        cout << "\nERROR: This donation has expired.\n";
        cout << "Allocation cancelled.\n";
        return;
    }

    if (donation->remainingQty < MIN_FOOD_QTY)
    {
        cout << "Not enough food remaining for allocation.\n";
        return;
    }

    Donor *donor = donorStore.find(donation->donorID);
    if (!donor)
    {
        cout << "Donor not found!\n";
        return;
    }

    int deliveryCount = 0;

    while (donation->remainingQty >= MIN_FOOD_QTY)
    {
        shared_ptr<Receiver> receiver = selectBestReceiver(*donation);
        if (!receiver)
        {
            cout << "\nNo more suitable receivers available.\n";
            break;
        }

        int totalTravelTime = 0;
        string failureReason = "";
        string volunteerID = findFeasibleVolunteer(*donation, *receiver, totalTravelTime, failureReason);

        if (volunteerID.empty())
        {
            cout << "\nCannot complete delivery for " << receiver->name << ": " << failureReason << "\n";
            break;
        }

        Volunteer *volunteer = volunteerStore.find(volunteerID);
        if (!volunteer)
        {
            cout << "Volunteer not found!\n";
            break;
        }

        double allocationQty = min(donation->remainingQty, receiver->remainingNeedQty);
        if (allocationQty < MIN_FOOD_QTY)
        {
            break;
        }

        double pickupDistance = locationGraph.shortestDistance(volunteer->currentLocation, donor->locationId);
        double deliveryDistance = locationGraph.shortestDistance(donor->locationId, receiver->locationId);

        if (pickupDistance < 0 || deliveryDistance < 0)
        {
            cout << "Route not available.\n";
            break;
        }

        int pickupTravelTime = calculateTravelTime(pickupDistance);
        int currentTime = simulationClock.getNow();
        int completionTime = currentTime + totalTravelTime;

        if (currentTime + pickupTravelTime > donation->expiryTime)
        {
            cout << "Food will expire before the volunteer reaches the donor for pickup.\n";
            break;
        }

        if (completionTime > donation->expiryTime)
        {
            cout << "Food will expire before reaching the receiver. The delivery cannot be completed within the food's expiry time.\n";
            break;
        }

        Delivery delivery;
        delivery.deliveryID = idGenerator.generateID("T");
        delivery.donationID = donationID;
        delivery.receiverID = receiver->receiverID;
        delivery.volunteerID = volunteerID;
        delivery.qty = allocationQty;
        delivery.status = DeliveryStatus::ASSIGNED;
        delivery.pickupTime = currentTime + pickupTravelTime;
        delivery.completionTime = completionTime;

        if (!deliveryStore.insert(delivery.deliveryID, delivery))
        {
            cout << "Could not create delivery.\n";
            break;
        }

        SimulationEvent pickupEvent;
        pickupEvent.eventTime = delivery.pickupTime;
        pickupEvent.deliveryID = delivery.deliveryID;
        pickupEvent.eventType = PICKUP_EVENT;
        eventHeap.push(pickupEvent);

        SimulationEvent completionEvent;
        completionEvent.eventTime = delivery.completionTime;
        completionEvent.deliveryID = delivery.deliveryID;
        completionEvent.eventType = DELIVERY_EVENT;
        eventHeap.push(completionEvent);

        cout << "Pickup and delivery events scheduled!\n";

        donation->remainingQty -= allocationQty;
        receiver->remainingNeedQty -= allocationQty;

        if (donation->remainingQty <= 0.000001)
        {
            donation->remainingQty = 0;
            donation->status = DonationStatus::FULLY_ALLOCATED;
        }
        else
        {
            donation->status = DonationStatus::PARTIALLY_ALLOCATED;
        }

        volunteer->freeAt = completionTime;

        logEvent("Delivery " + delivery.deliveryID +
                 " created for donation " + donationID +
                 ". Quantity: " + formatKg(allocationQty) + " kg.");

        deliveryCount++;

        cout << "\n--- DELIVERY CREATED ---\n";
        cout << "Delivery ID: " << delivery.deliveryID << "\n";
        cout << "Receiver: " << receiver->name << "\n";
        cout << "Volunteer: " << volunteerID << "\n";
        cout << "Allocated Quantity: " << allocationQty << " kg\n";
        cout << "Remaining Donation: " << donation->remainingQty << " kg\n";
        cout << "Remaining Receiver Need: " << receiver->remainingNeedQty << " kg\n";
    }

    cout << "\n================================\n";
    cout << "ALLOCATION PROCESS COMPLETED\n";
    cout << "Total Deliveries Created: " << deliveryCount << "\n";
    cout << "Unallocated Food: " << donation->remainingQty << " kg\n";
    cout << "================================\n";
}

void testGreedySelection()
{
    cout << "\n--- TEST GREEDY MATCHING ---\n";
    string donationID = readNonEmpty("Enter Donation ID: ");
    FoodDonation *donation = donationStore.find(donationID);

    if (donation == nullptr)
    {
        cout << "Donation not found!\n";
        return;
    }

    if (donation->remainingQty < MIN_FOOD_QTY)
    {
        cout << "Insufficient remaining quantity for delivery.\n";
        return;
    }

    shared_ptr<Receiver> selected = selectBestReceiver(*donation);
    if (selected == nullptr)
    {
        cout << "\nNo suitable receiver could be selected.\n";
    }
}

void registerNGO()
{
    cout << "\n--- NGO REGISTRATION ---\n";
    string name = readNonEmpty("Enter NGO name: ");
    string phone = readPhone();
    string location = readLocation();
    string food = normalizeFoodType(readNonEmpty("Enter required food type: "));
    double quantity = readPositiveDouble("Enter required quantity (kg): ");

    cout << "\nNeed Priority:\n";
    cout << "1. Normal\n";
    cout << "2. High\n";
    cout << "3. Emergency\n";

    int choice;
    while (true)
    {
        choice = readInt("Enter priority: ");
        if (choice >= 1 && choice <= 3)
        {
            break;
        }
        cout << "Choose between 1 and 3.\n";
    }

    NeedPriority priority = static_cast<NeedPriority>(choice);
    string id = idGenerator.generateID("R");

    shared_ptr<Receiver> receiver =
        make_shared<NGO>(id, name, phone, location, food, quantity, priority);

    if (receiverStore.insert(id, receiver))
    {
        cout << "\nNGO registered successfully!\n";
        cout << "Generated Receiver ID: " << id << endl;
    }
    else
    {
        cout << "\nNGO registration failed!\n";
    }
}

void registerDonor()
{
    Donor d;
    cout << "\n--- Register Donor ---\n";
    d.donorID = idGenerator.generateID("D");
    d.name = readNonEmpty("Enter donor name: ");
    d.phone = readPhone();
    d.locationId = readLocation();

    if (donorStore.insert(d.donorID, d))
    {
        cout << "\nDonor registered successfully!\n";
        cout << "Donor ID: " << d.donorID << "\n";
    }
    else
    {
        cout << "Donor registration failed!\n";
    }
}

void registerVolunteer()
{
    Volunteer v;
    cout << "\n--- Register Volunteer ---\n";
    v.volunteerID = idGenerator.generateID("V");
    v.name = readNonEmpty("Enter volunteer name: ");
    v.phone = readPhone();
    v.currentLocation = readLocation();
    v.freeAt = 0;

    if (volunteerStore.insert(v.volunteerID, v))
    {
        cout << "\nVolunteer registered successfully!\n";
        cout << "Volunteer ID: " << v.volunteerID << "\n";
    }
    else
    {
        cout << "Volunteer registration failed!\n";
    }
}

void registerDonation()
{
    FoodDonation f;
    cout << "\n--- Register Food Donation ---\n";
    f.donationID = idGenerator.generateID("F");
    f.donorID = readNonEmpty("Enter Donor ID: ");

    if (!donorStore.contains(f.donorID))
    {
        cout << "Donor not found! Please register the donor first.\n";
        return;
    }

    f.foodType = normalizeFoodType(readNonEmpty("Enter food type: "));
    f.totalQty = readPositiveDouble("Enter food quantity (minimum 2 kg): ");
    f.remainingQty = f.totalQty;

    int expiryMinutes = readInt("Enter expiry time in minutes from now: ");
    while (expiryMinutes <= 0)
    {
        cout << "Expiry time must be greater than zero.\n";
        expiryMinutes = readInt("Enter expiry time in minutes from now: ");
    }

    f.expiryTime = simulationClock.getNow() + expiryMinutes;

    int choice = readInt("Is the food ready to eat? (1 = Yes, 0 = No): ");
    while (choice != 0 && choice != 1)
    {
        cout << "Enter 1 for Yes or 0 for No.\n";
        choice = readInt("Is the food ready to eat? (1 = Yes, 0 = No): ");
    }

    f.readyToEat = (choice == 1);
    f.status = DonationStatus::AVAILABLE;

    if (donationStore.insert(f.donationID, f))
    {
        donationExpiryHeap.push(f.expiryTime, f.donationID);
        cout << "\nFood donation registered successfully!\n";
        cout << "Donation ID: " << f.donationID << "\n";
        cout << "Quantity: " << f.totalQty << " kg\n";
    }
    else
    {
        cout << "Donation registration failed!\n";
    }
}

void viewAllDonations()
{
    cout << "\n--- ALL FOOD DONATIONS ---\n";
    vector<FoodDonation> donations = donationStore.getAll();

    if (donations.empty())
    {
        cout << "No food donations found.\n";
        return;
    }

    for (const auto &f : donations)
    {
        cout << "\nDonation ID: " << f.donationID;
        cout << "\nDonor ID: " << f.donorID;
        cout << "\nFood Type: " << f.foodType;
        cout << "\nTotal Quantity: " << f.totalQty << " kg";
        cout << "\nRemaining Quantity: " << f.remainingQty << " kg";
        cout << "\nExpiry Time: " << f.expiryTime << " (" << Clock::formatTime(f.expiryTime) << ")";
        cout << "\nReady to Eat: " << (f.readyToEat ? "Yes" : "No");
        cout << "\nStatus: ";

        switch (f.status)
        {
        case DonationStatus::AVAILABLE: cout << "AVAILABLE"; break;
        case DonationStatus::WAITING: cout << "WAITING"; break;
        case DonationStatus::PARTIALLY_ALLOCATED: cout << "PARTIALLY ALLOCATED"; break;
        case DonationStatus::FULLY_ALLOCATED: cout << "FULLY ALLOCATED"; break;
        case DonationStatus::EXPIRED: cout << "EXPIRED"; break;
        }
        cout << "\n-----------------------------\n";
    }
}

void viewNextPriorityDonation()
{
    cout << "\n--- NEXT PRIORITY DONATION ---\n";
    DonationHeapNode next;

    if (!donationExpiryHeap.peek(next))
    {
        cout << "No donations available in the priority queue.\n";
        return;
    }

    FoodDonation *f = donationStore.find(next.donationID);
    if (f == nullptr)
    {
        cout << "Donation record not found.\n";
        return;
    }

    cout << "Donation ID: " << f->donationID << "\n";
    cout << "Food Type: " << f->foodType << "\n";
    cout << "Quantity: " << f->remainingQty << " kg\n";
    cout << "Expiry Time: " << f->expiryTime << " (" << Clock::formatTime(f->expiryTime) << ")\n";
    cout << "\nThis donation has the earliest expiry time.\n";
}

void searchReceiver()
{
    cout << "\n--- SEARCH RECEIVER ---\n";
    string id = readNonEmpty("Enter Receiver ID: ");
    shared_ptr<Receiver> *ptr = receiverStore.find(id);

    if (ptr == nullptr)
    {
        cout << "Receiver not found.\n";
        return;
    }

    Receiver *r = ptr->get();
    cout << "\nReceiver Details\n";
    cout << "ID: " << r->receiverID << endl;
    cout << "Name: " << r->name << endl;
    cout << "Type: " << r->getReceiverType() << endl;
    cout << "Phone: " << r->phone << endl;
    cout << "Location: " << r->locationId << endl;
    cout << "Food: " << r->foodType << endl;
    cout << "Required Quantity: " << r->requiredQty << " kg\n";
    cout << "Remaining Need: " << r->remainingNeedQty << " kg\n";
}

void viewAllDeliveries()
{
    cout << "\n========== DELIVERY TRACKING ==========\n";
    vector<Delivery> deliveries = deliveryStore.getAll();

    if (deliveries.empty())
    {
        cout << "No deliveries found!\n";
        return;
    }

    for (const auto &delivery : deliveries)
    {
        cout << "\n-----------------------------------\n";
        cout << "Delivery ID: " << delivery.deliveryID << "\n";
        cout << "Donation ID: " << delivery.donationID << "\n";
        cout << "Receiver ID: " << delivery.receiverID << "\n";
        cout << "Volunteer ID: " << delivery.volunteerID << "\n";
        cout << "Quantity: " << delivery.qty << " kg\n";
        cout << "Status: " << getDeliveryStatusName(delivery.status) << "\n";
        cout << "Pickup Time: " << delivery.pickupTime << " (" << Clock::formatTime(delivery.pickupTime) << ")\n";
        cout << "Completion Time: " << delivery.completionTime << " (" << Clock::formatTime(delivery.completionTime) << ")\n";
    }

    cout << "\nTotal Deliveries: " << deliveries.size() << "\n";
    cout << "=======================================\n";
}

void viewEventLog()
{
    cout << "\n========== SIMULATION EVENT LOG ==========\n";
    if (eventLog.empty())
    {
        cout << "No events recorded yet.\n";
        return;
    }

    for (size_t i = 0; i < eventLog.size(); i++)
    {
        cout << i + 1 << ". " << eventLog[i] << "\n";
    }

    cout << "\nTotal Events: " << eventLog.size() << "\n";
    cout << "==========================================\n";
}

void runTests()
{
    cout << "\n--- RUNNING BASIC TESTS ---\n";

    RecordStore<int> testStore;
    assert(testStore.insert("A001", 100));
    assert(!testStore.insert("A001", 200));

    int *value = testStore.find("A001");
    assert(value != nullptr);
    assert(*value == 100);

    assert(testStore.update("A001", 200));
    assert(*testStore.find("A001") == 200);

    assert(testStore.remove("A001"));
    assert(testStore.find("A001") == nullptr);
    assert(testStore.size() == 0);


    RecordStore<int> collisionStore(1, 1000.0);
    assert(collisionStore.insert("C001", 10));
    assert(collisionStore.insert("C002", 20));
    assert(collisionStore.insert("C003", 30));
    assert(collisionStore.insert("C004", 40));
    assert(!collisionStore.insert("C002", 99));
    auto colInfo = collisionStore.bucketInfo();
    assert(colInfo.bucketCount == 1);
    assert(colInfo.buckets.size() == 1);
    assert(colInfo.buckets[0].index == 0);
    assert(colInfo.buckets[0].chainLength == 4);
    assert(colInfo.buckets[0].keys.size() == 4);
    assert(*collisionStore.find("C003") == 30);
    assert(collisionStore.update("C003", 33));
    assert(*collisionStore.find("C003") == 33);
    assert(collisionStore.remove("C002"));
    assert(collisionStore.size() == 3);
    assert(collisionStore.find("C002") == nullptr);
    assert(*collisionStore.find("C001") == 10);
    assert(*collisionStore.find("C004") == 40);


    RecordStore<int> bigStore;
    assert(bigStore.insert("A_KEEP", 999));
    int *keptPtr = bigStore.find("A_KEEP");
    assert(keptPtr != nullptr && *keptPtr == 999);

    for (int i = 0; i < 1000; ++i)
    {
        ostringstream oss;
        oss << "K" << setw(4) << setfill('0') << i;
        assert(bigStore.insert(oss.str(), i));
    }
    assert(bigStore.size() == 1001);
    assert(bigStore.bucketInfo().bucketCount > 16);
    assert(bigStore.find("A_KEEP") == keptPtr);
    assert(*keptPtr == 999);

    vector<int> allVals = bigStore.getAll();
    assert(allVals.size() == 1001);
    assert(allVals[0] == 999);
    for (int i = 0; i < 1000; ++i)
    {
        assert(allVals[i + 1] == i);
    }

    for (int i = 0; i < 500; ++i)
    {
        ostringstream oss;
        oss << "K" << setw(4) << setfill('0') << i;
        assert(bigStore.remove(oss.str()));
    }
    assert(bigStore.size() == 501);
    assert(bigStore.find("A_KEEP") == keptPtr);
    assert(*keptPtr == 999);


    FIFOQueue<string> testQ;
    assert(testQ.empty());
    assert(testQ.size() == 0);
    string qOut;
    assert(!testQ.dequeue(qOut));
    assert(!testQ.front(qOut));

    testQ.enqueue("F001");
    testQ.enqueue("F002");
    testQ.enqueue("F003");
    assert(!testQ.empty());
    assert(testQ.size() == 3);
    assert(testQ.front(qOut) && qOut == "F001");

    vector<string> qVec = testQ.toVector();
    assert(qVec.size() == 3 && qVec[0] == "F001" && qVec[1] == "F002" && qVec[2] == "F003");

    assert(testQ.dequeue(qOut) && qOut == "F001");
    assert(testQ.size() == 2);
    assert(testQ.dequeue(qOut) && qOut == "F002");
    assert(testQ.dequeue(qOut) && qOut == "F003");
    assert(testQ.empty());
    assert(testQ.size() == 0);
    assert(!testQ.dequeue(qOut));


    FoodDonation dupTest{"F999", "D001", "rice", 5.0, 5.0, 100, true, DonationStatus::AVAILABLE, false};
    FIFOQueue<string> dedupQ;
    if (!dupTest.inWaitingQueue) {
        dedupQ.enqueue(dupTest.donationID);
        dupTest.inWaitingQueue = true;
    }
    if (!dupTest.inWaitingQueue) {
        dedupQ.enqueue(dupTest.donationID);
    }
    assert(dedupQ.size() == 1);

    IDGenerator testGenerator;
    assert(testGenerator.generateID("D") == "D001");
    assert(testGenerator.generateID("D") == "D002");

    Clock testClock;
    assert(testClock.getNow() == 0);
    assert(testClock.advanceBy(30));
    assert(testClock.getNow() == 30);
    assert(!testClock.advanceBy(0));


    assert(Clock::formatTime(0) == "Day 1, 14:00");
    assert(Clock::formatTime(60) == "Day 1, 15:00");
    assert(Clock::formatTime(1440) == "Day 2, 14:00");

    cout << "All basic tests passed!\n";
}

void runConsoleMenu()
{
    while (true)
    {
        cout << "\n====================================\n";
        cout << " SMART FOOD REDISTRIBUTION NETWORK\n";
        cout << "====================================\n";
        cout << "Current Time: " << simulationClock.getFormattedTime() << "\n";

        cout << "\n1. Register NGO";
        cout << "\n2. Search Receiver";
        cout << "\n3. View Receiver Count";
        cout << "\n4. Advance Simulation Clock";
        cout << "\n5. Run Basic Tests";
        cout << "\n6. Exit";
        cout << "\n7. Register Donor\n";
        cout << "8. Register Volunteer\n";
        cout << "9. Register Food Donation\n";
        cout << "10. View All Food Donations\n";
        cout << "11. View Next Priority Donation\n";
        cout << "12. Find Shortest Distance\n";
        cout << "13. Calculate Volunteer Travel Time\n";
        cout << "14. Greedy Receiver Selection\n";
        cout << "15. Check Volunteer Feasibility\n";
        cout << "16. Allocate Food Donation\n";
        cout << "17. Reset and Load Demo Data\n";
        cout << "18. View All Deliveries\n";
        cout << "19. View Simulation Event Log\n";

        cout << "\n";
        int choice = readInt("\nEnter your choice: ");

        switch (choice)
        {
        case 1:
            registerNGO();
            break;
        case 2:
            searchReceiver();
            break;
        case 3:
            cout << "Total Receivers: " << receiverStore.size() << endl;
            break;
        case 4:
        {
            int minutes = readInt("Advance clock by how many minutes? ");
            if (minutes > 0)
            {
                int targetTime = simulationClock.getNow() + minutes;
                vector<string> events = processEventsUntil(targetTime);
                for (const auto &e : events)
                {
                    cout << e << "\n";
                }
                cout << "\nClock updated: " << simulationClock.getFormattedTime() << endl;
            }
            else
            {
                cout << "Enter a positive number of minutes.\n";
            }
            break;
        }
        case 5:
            runTests();
            break;
        case 6:
            cout << "Exiting application. Goodbye!\n";
            return;
        case 7:
            registerDonor();
            break;
        case 8:
            registerVolunteer();
            break;
        case 9:
            registerDonation();
            break;
        case 10:
            viewAllDonations();
            break;
        case 11:
            viewNextPriorityDonation();
            break;
        case 12:
            testShortestDistance();
            break;
        case 13:
            testTravelTime();
            break;
        case 14:
            testGreedySelection();
            break;
        case 15:
            testVolunteerFeasibility();
            break;
        case 16:
            allocateDonation();
            break;
        case 17:
        {
            cout << "\nWARNING: This will delete all existing records!\n";
            int confirm = readInt("Continue? (1 = Yes, 0 = No): ");
            if (confirm == 1)
            {
                seedDemoData();
                cout << "Demo data reset successfully!\n";
            }
            else
            {
                cout << "Demo reset cancelled.\n";
            }
            break;
        }
        case 18:
            viewAllDeliveries();
            break;
        case 19:
            viewEventLog();
            break;
        default:
            cout << "Invalid menu choice.\n";
        }
    }
}

void runAutomatedTests()
{
    cout << "\n============================================\n";
    cout << " RUNNING AUTOMATED SPECIFICATION TESTS\n";
    cout << "============================================\n";





    seedDemoData();



    double distPickup = locationGraph.shortestDistance("L009", "L001");
    int pickupMinutes = calculateTravelTime(distPickup);
    cout << "\n[TEST 1] Dijkstra Route L009 -> L001:\n";
    cout << "  Distance: " << distPickup << " km, Travel Time: " << pickupMinutes << " mins\n";
    assert(distPickup == 23.0);
    assert(pickupMinutes == 69);


    double distDelivery = locationGraph.shortestDistance("L001", "L002");
    int deliveryMinutes = calculateTravelTime(distDelivery);
    cout << "[TEST 1] Dijkstra Route L001 -> L002:\n";
    cout << "  Distance: " << distDelivery << " km, Travel Time: " << deliveryMinutes << " mins\n";
    assert(distDelivery == 5.0);
    assert(deliveryMinutes == 15);
    cout << "  Total complete journey: " << (pickupMinutes + deliveryMinutes) << " mins (69m pickup + 15m delivery)\n";
    assert(pickupMinutes + deliveryMinutes == 84);
    cout << "  ==> PASS: Complete journey calculated correctly.\n";


    donorStore.clear();
    receiverStore.clear();
    volunteerStore.clear();
    donationStore.clear();

    Donor donorTest{"D_TEST", "Test Donor", "1111111111", "L001"};
    donorStore.insert(donorTest.donorID, donorTest);

    shared_ptr<Receiver> receiverTest = make_shared<NGO>(
        "R_TEST", "Test NGO", "2222222222", "L002",
        normalizeFoodType("Rice"), 5.0, NeedPriority::HIGH
    );
    receiverStore.insert(receiverTest->receiverID, receiverTest);

    Volunteer volTest{"V_TEST", "Volunteer L009", "3333333333", "L009", 0};
    volunteerStore.insert(volTest.volunteerID, volTest);





    FoodDonation donCaseA;
    donCaseA.donationID = "F_CASE_A";
    donCaseA.donorID = donorTest.donorID;
    donCaseA.foodType = normalizeFoodType("Rice");
    donCaseA.totalQty = 10.0;
    donCaseA.remainingQty = 10.0;
    donCaseA.expiryTime = simulationClock.getNow() + 60;
    donCaseA.status = DonationStatus::AVAILABLE;
    donationStore.insert(donCaseA.donationID, donCaseA);

    FeasibilityAssessment resA = assessVolunteerFeasibility(donCaseA, *receiverTest);
    cout << "\n[TEST 2] Case A (Food expires at 60m, pickup arrives at 69m):\n";
    cout << "  Status: " << (resA.status == FeasibilityStatus::EXPIRES_BEFORE_PICKUP ? "EXPIRES_BEFORE_PICKUP" : "OTHER") << "\n";
    cout << "  Reason: \"" << resA.reason << "\"\n";
    assert(resA.status == FeasibilityStatus::EXPIRES_BEFORE_PICKUP);
    assert(resA.reason == "Food will expire before the volunteer reaches the donor for pickup.");
    cout << "  ==> PASS: Case A correctly detected and reason matched.\n";





    FoodDonation donCaseB;
    donCaseB.donationID = "F_CASE_B";
    donCaseB.donorID = donorTest.donorID;
    donCaseB.foodType = normalizeFoodType("Rice");
    donCaseB.totalQty = 10.0;
    donCaseB.remainingQty = 10.0;
    donCaseB.expiryTime = simulationClock.getNow() + 75;
    donCaseB.status = DonationStatus::AVAILABLE;
    donationStore.insert(donCaseB.donationID, donCaseB);

    FeasibilityAssessment resB = assessVolunteerFeasibility(donCaseB, *receiverTest);
    cout << "\n[TEST 3] Case B (Food expires at 75m, pickup at 69m, delivery at 84m):\n";
    cout << "  Status: " << (resB.status == FeasibilityStatus::EXPIRES_DURING_DELIVERY ? "EXPIRES_DURING_DELIVERY" : "OTHER") << "\n";
    cout << "  Reason: \"" << resB.reason << "\"\n";
    assert(resB.status == FeasibilityStatus::EXPIRES_DURING_DELIVERY);
    assert(resB.reason == "Food will expire before reaching the receiver. The delivery cannot be completed within the food's expiry time.");
    cout << "  ==> PASS: Case B correctly detected and reason matched.\n";





    FoodDonation donCaseC;
    donCaseC.donationID = "F_CASE_C";
    donCaseC.donorID = donorTest.donorID;
    donCaseC.foodType = normalizeFoodType("Rice");
    donCaseC.totalQty = 10.0;
    donCaseC.remainingQty = 10.0;
    donCaseC.expiryTime = simulationClock.getNow() + 90;
    donCaseC.status = DonationStatus::AVAILABLE;
    donationStore.insert(donCaseC.donationID, donCaseC);

    FeasibilityAssessment resC = assessVolunteerFeasibility(donCaseC, *receiverTest);
    cout << "\n[TEST 4] Case C (Food expires at 90m, delivery completes at 84m):\n";
    cout << "  Status: " << (resC.status == FeasibilityStatus::FEASIBLE ? "FEASIBLE" : "OTHER") << "\n";
    cout << "  Volunteer: " << resC.volunteerID << ", Travel time: " << resC.totalTravelMinutes << " mins\n";
    assert(resC.status == FeasibilityStatus::FEASIBLE);
    assert(resC.volunteerID == "V_TEST");
    assert(resC.totalTravelMinutes == 84);
    cout << "  ==> PASS: Case C correctly identified as feasible.\n";


    AllocationResult allocC = allocateDonationById(donCaseC.donationID);
    assert(!allocC.deliveriesCreated.empty());
    assert(allocC.deliveriesCreated[0].qty == 5.0);
    FoodDonation *donStored = donationStore.find(donCaseC.donationID);
    assert(donStored != nullptr && donStored->remainingQty == 5.0);
    cout << "  ==> PASS: Case C allocation successfully created delivery and updated quantities.\n";



    volTest.freeAt = simulationClock.getNow() + 100;
    volunteerStore.insert(volTest.volunteerID, volTest);

    FeasibilityAssessment resBusy = assessVolunteerFeasibility(donCaseC, *receiverTest);
    cout << "\n[TEST 5] Genuinely unavailable volunteer (volunteer busy until T=100):\n";
    cout << "  Status: " << (resBusy.status == FeasibilityStatus::NO_AVAILABLE_VOLUNTEER ? "NO_AVAILABLE_VOLUNTEER" : "OTHER") << "\n";
    cout << "  Reason: \"" << resBusy.reason << "\"\n";
    assert(resBusy.status == FeasibilityStatus::NO_AVAILABLE_VOLUNTEER);
    assert(resBusy.reason.find("all volunteers are busy") != string::npos);
    cout << "  ==> PASS: Busy volunteer correctly distinguished from expiry.\n";

    cout << "\n============================================\n";
    cout << " ALL AUTOMATED SPECIFICATION TESTS PASSED!\n";
    cout << "============================================\n\n";
}





int main(int argc, char *argv[])
{

    seedDemoData();

    bool consoleMode = false;
    bool testMode = false;
    for (int i = 1; i < argc; ++i)
    {
        if (string(argv[i]) == "--console")
        {
            consoleMode = true;
            break;
        }
        else if (string(argv[i]) == "--test")
        {
            testMode = true;
            break;
        }
    }

    if (testMode)
    {
        runAutomatedTests();
        return 0;
    }

    if (consoleMode)
    {
        runConsoleMenu();
        return 0;
    }


    startServer(8080);
    return 0;
}
