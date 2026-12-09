#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <arpa/inet.h>
#include <time.h>

struct Part {
    int id;
    char name[50];
    char revision[10];
    char status[20];
    float cost;
    struct Part *next;
};

struct Part *head = NULL;
pthread_mutex_t list_lock = PTHREAD_MUTEX_INITIALIZER;

void clearInputBuffer() {
    int c;
    while ((c = getchar()) != '\n' && c != '\r' && c != EOF);
}

void addPart(int id, const char *name, const char *rev, const char *status, float cost) {
    struct Part *newNode = (struct Part *)malloc(sizeof(struct Part));
    if (newNode == NULL) {
        printf("Memory allocation failed!\n");
        return;
    }

    newNode->id = id;
    strcpy(newNode->name, name);
    strcpy(newNode->revision, rev);
    strcpy(newNode->status, status);
    newNode->cost = cost;
    newNode->next = NULL;

    pthread_mutex_lock(&list_lock);
    if (head == NULL) {
        head = newNode;
    } else {
        struct Part *temp = head;
        while (temp->next != NULL) {
            temp = temp->next;
        }
        temp->next = newNode;
    }
    pthread_mutex_unlock(&list_lock);
}

void displayParts() {
    pthread_mutex_lock(&list_lock);
    if (head == NULL) {
        pthread_mutex_unlock(&list_lock);
        printf("\n[!] No parts in the system.\n");
        return;
    }

    printf("\n%-6s | %-20s | %-8s | %-12s | %-10s\n", "ID", "Part Name", "Rev", "Status", "Cost (INR)");
    printf("-------------------------------------------------------------------\n");
    struct Part *temp = head;
    while (temp != NULL) {
        printf("%-6d | %-20s | %-8s | %-12s | %-10.2f\n",
               temp->id, temp->name, temp->revision, temp->status, temp->cost);
        temp = temp->next;
    }
    pthread_mutex_unlock(&list_lock);
}

void updatePartStatus(int id, const char *newStatus, const char *newRev) {
    pthread_mutex_lock(&list_lock);
    struct Part *temp = head;
    while (temp != NULL) {
        if (temp->id == id) {
            strcpy(temp->status, newStatus);
            strcpy(temp->revision, newRev);
            pthread_mutex_unlock(&list_lock);
            printf("\n[+] Part ID %d updated to Status: %s (Rev: %s)\n", id, newStatus, newRev);
            return;
        }
        temp = temp->next;
    }
    pthread_mutex_unlock(&list_lock);
    printf("\n[!] Part ID %d not found.\n", id);
}

void sortPartsByCost() {
    pthread_mutex_lock(&list_lock);
    if (head == NULL || head->next == NULL) {
        pthread_mutex_unlock(&list_lock);
        return;
    }

    int swapped;
    struct Part *ptr1;
    struct Part *lptr = NULL;

    do {
        swapped = 0;
        ptr1 = head;

        while (ptr1->next != lptr) {
            if (ptr1->cost > ptr1->next->cost) {
                int tempId = ptr1->id;
                char tempName[50], tempRev[10], tempStatus[20];
                float tempCost = ptr1->cost;

                strcpy(tempName, ptr1->name);
                strcpy(tempRev, ptr1->revision);
                strcpy(tempStatus, ptr1->status);

                ptr1->id = ptr1->next->id;
                strcpy(ptr1->name, ptr1->next->name);
                strcpy(ptr1->revision, ptr1->next->revision);
                strcpy(ptr1->status, ptr1->next->status);
                ptr1->cost = ptr1->next->cost;

                ptr1->next->id = tempId;
                strcpy(ptr1->next->name, tempName);
                strcpy(ptr1->next->revision, tempRev);
                strcpy(ptr1->next->status, tempStatus);
                ptr1->next->cost = tempCost;

                swapped = 1;
            }
            ptr1 = ptr1->next;
        }
        lptr = ptr1;
    } while (swapped);
    pthread_mutex_unlock(&list_lock);

    printf("\n[+] Parts sorted by cost (Low to High).\n");
}

void exportToCSV() {
    pthread_mutex_lock(&list_lock);
    if (head == NULL) {
        pthread_mutex_unlock(&list_lock);
        printf("\n[!] No parts to export.\n");
        return;
    }

    char filename[64];
    char filepath[128];
    long ts = (long)time(NULL);
    snprintf(filename, sizeof(filename), "bom_%ld.csv", ts);
    snprintf(filepath, sizeof(filepath), "/app/data/%s", filename);

    FILE *fp = fopen(filepath, "w");
    if (fp == NULL) {
        pthread_mutex_unlock(&list_lock);
        printf("\n[!] Could not open file for writing.\n");
        return;
    }

    fprintf(fp, "ID,Part Name,Revision,Status,Cost\n");
    struct Part *temp = head;
    while (temp != NULL) {
        fprintf(fp, "%d,%s,%s,%s,%.2f\n",
                temp->id, temp->name, temp->revision, temp->status, temp->cost);
        temp = temp->next;
    }

    fclose(fp);
    pthread_mutex_unlock(&list_lock);

    printf("\n[+] Exported to unique file: %s\n", filename);
    printf("[+] Download link:\n");
    printf("    http://35.172.24", filename);
}


void *csvDownloadServer(void *arg) {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(8081);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) return NULL;
    listen(server_fd, 5);

    while (1) {
        int client_fd = accept(server_fd, NULL, NULL);
        if (client_fd < 0) continue;

        char req[512] = {0};
        read(client_fd, req, sizeof(req) - 1);

        char requested_file[64] = {0};
        sscanf(req, "GET /%63s ", requested_file);

        char filepath[128] = {0};
        if (strlen(requested_file) > 0 && strstr(requested_file, "..") == NULL) {
            snprintf(filepath, sizeof(filepath), "/app/data/%s", requested_file);
        }

        FILE *fp = (strlen(filepath) > 0) ? fopen(filepath, "rb") : NULL;
        if (fp != NULL) {
            fseek(fp, 0, SEEK_END);
            long fsize = ftell(fp);
            rewind(fp);

            char *body = malloc(fsize);
            fread(body, 1, fsize, fp);
            fclose(fp);

            char header[512];
            int hlen = snprintf(header, sizeof(header),
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: text/csv\r\n"
                "Content-Disposition: attachment; filename=\"%s\"\r\n"
                "Content-Length: %ld\r\n"
                "Connection: close\r\n\r\n", requested_file, fsize);

            write(client_fd, header, hlen);
            write(client_fd, body, fsize);
            free(body);
        } else {
            const char *not_found =
                "HTTP/1.1 404 Not Found\r\n"
                "Content-Type: text/plain\r\n"
                "Connection: close\r\n\r\n"
                "File not found. Export your BOM first using Option 5.";
            write(client_fd, not_found, strlen(not_found));
        }
        close(client_fd);
    }
    return NULL;
}


void freeList() {
    pthread_mutex_lock(&list_lock);
    struct Part *temp;
    while (head != NULL) {
        temp = head;
        head = head->next;
        free(temp);
    }
    pthread_mutex_unlock(&list_lock);
}

int main() {
    setvbuf(stdout, NULL, _IONBF, 0);

    pthread_t server_thread;
    pthread_create(&server_thread, NULL, csvDownloadServer, NULL);
    pthread_detach(server_thread);

    int choice, id;
    char name[50], rev[10], status[20];
    float cost;

    while (1) {
        printf("\n=== Mini PLM: Engineering Part & Lifecycle Tracker ===\n");
        printf("1. Add New Part\n");
        printf("2. View All Parts\n");
        printf("3. Update Part Lifecycle Status & Revision\n");
        printf("4. Sort Parts by Cost (Bubble Sort)\n");
        printf("5. Export BOM to CSV\n");
        printf("6. Exit\n");
        printf("Enter choice: ");

        if (scanf("%d", &choice) != 1) {
            printf("[!] Please enter a valid menu number (1-6).\n");
            clearInputBuffer();
            continue;
        }
        clearInputBuffer();

        switch (choice) {
            case 1:
                printf("Enter Part ID (numbers only): ");
                while (scanf("%d", &id) != 1) {
                    printf("[!] Invalid ID. Enter numbers only: ");
                    clearInputBuffer();
                }
                clearInputBuffer();

                printf("Enter Part Name: ");
                fgets(name, sizeof(name), stdin);
                name[strcspn(name, "\r\n")] = 0;

                printf("Enter Revision (e.g., v1.0): ");
                fgets(rev, sizeof(rev), stdin);
                rev[strcspn(rev, "\r\n")] = 0;

                printf("Enter Status (Design/Testing/Released): ");
                fgets(status, sizeof(status), stdin);
                status[strcspn(status, "\r\n")] = 0;

                printf("Enter Unit Cost: ");
                while (scanf("%f", &cost) != 1) {
                    printf("[!] Invalid cost. Enter a number: ");
                    clearInputBuffer();
                }
                clearInputBuffer();

                addPart(id, name, rev, status, cost);
                printf("[+] Part added successfully.\n");
                break;

            case 2:
                displayParts();
                break;

            case 3:
                printf("Enter Part ID to update: ");
                while (scanf("%d", &id) != 1) {
                    printf("[!] Invalid ID. Enter numbers only: ");
                    clearInputBuffer();
                }
                clearInputBuffer();

                printf("Enter New Status (Design/Testing/Released): ");
                fgets(status, sizeof(status), stdin);
                status[strcspn(status, "\r\n")] = 0;

                printf("Enter New Revision (e.g., v2.0): ");
                fgets(rev, sizeof(rev), stdin);
                rev[strcspn(rev, "\r\n")] = 0;

                updatePartStatus(id, status, rev);
                break;

            case 4:
                sortPartsByCost();
                displayParts();
                break;

            case 5:
                exportToCSV("/app/data/bom_report.csv");
                break;

            case 6:
                freeList();
                printf("Memory freed. Exiting...\n");
                return 0;

            default:
                printf("[!] Invalid choice. Try again.\n");
        }
    }
}

