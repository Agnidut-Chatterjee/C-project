#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <pthread.h>
#include <arpa/inet.h>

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
    if (newNode == NULL) return;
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
        while (temp->next != NULL) temp = temp->next;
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
            printf("\n[+] Part ID %d updated.\n", id);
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
    struct Part *ptr1, *lptr = NULL;
    do {
        swapped = 0;
        ptr1 = head;
        while (ptr1->next != lptr) {
            if (ptr1->cost > ptr1->next->cost) {
                int tId = ptr1->id;
                char tName[50], tRev[10], tStat[20];
                float tCost = ptr1->cost;
                strcpy(tName, ptr1->name); strcpy(tRev, ptr1->revision); strcpy(tStat, ptr1->status);
                ptr1->id = ptr1->next->id;
                strcpy(ptr1->name, ptr1->next->name); strcpy(ptr1->revision, ptr1->next->revision); strcpy(ptr1->status, ptr1->next->status);
                ptr1->cost = ptr1->next->cost;
                ptr1->next->id = tId;
                strcpy(ptr1->next->name, tName); strcpy(ptr1->next->revision, tRev); strcpy(ptr1->next->status, tStat);
                ptr1->next->cost = tCost;
                swapped = 1;
            }
            ptr1 = ptr1->next;
        }
        lptr = ptr1;
    } while (swapped);
    pthread_mutex_unlock(&list_lock);
    printf("\n[+] Parts sorted by cost.\n");
}

void exportToCSV() {
    pthread_mutex_lock(&list_lock);
    if (head == NULL) {
        pthread_mutex_unlock(&list_lock);
        printf("\n[!] No parts to export.\n");
        return;
    }
    char filename[64], filepath[128];
    snprintf(filename, sizeof(filename), "bom_%ld.csv", (long)time(NULL));
    snprintf(filepath, sizeof(filepath), "/app/data/%s", filename);

    FILE *fp = fopen(filepath, "w");
    if (fp == NULL) {
        pthread_mutex_unlock(&list_lock);
        printf("\n[!] Could not open file.\n");
        return;
    }
    fprintf(fp, "ID,Part Name,Revision,Status,Cost\n");
    for (struct Part *t = head; t != NULL; t = t->next) {
        fprintf(fp, "%d,%s,%s,%s,%.2f\n", t->id, t->name, t->revision, t->status, t->cost);
    }
    fclose(fp);
    pthread_mutex_unlock(&list_lock);

    printf("\n[+] Exported: %s\n[+] Uploading to private S3 bucket...\n", filename);
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "aws s3 cp %s s3://agnidut-plm-backups-2026/%s --quiet", filepath, filename);
    if (system(cmd) == 0) {
        printf("[+] Secure HTTPS Download Link (valid 1 hour):\n\n");
        fflush(stdout);
        snprintf(cmd, sizeof(cmd), "aws s3 presign s3://agnidut-plm-backups-2026/%s --expires-in 3600", filename);
        system(cmd);
        printf("\n");
    } else {
        printf("[!] Direct EC2 Link: http:%c%c35.172.24.125:8081/%s\n", '/', '/', filename);
    }
}

void *csvDownloadServer(void *arg) {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in addr = { .sin_family = AF_INET, .sin_addr.s_addr = INADDR_ANY, .sin_port = htons(8081) };
    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) return NULL;
    listen(server_fd, 5);

    while (1) {
        int client_fd = accept(server_fd, NULL, NULL);
        if (client_fd < 0) continue;
        char req[512] = {0}, req_file[64] = {0}, filepath[128] = {0};
        read(client_fd, req, sizeof(req) - 1);
        sscanf(req, "GET /%63s ", req_file);
        if (strlen(req_file) > 0 && strstr(req_file, "..") == NULL) {
            snprintf(filepath, sizeof(filepath), "/app/data/%s", req_file);
        }
        FILE *fp = (strlen(filepath) > 0) ? fopen(filepath, "rb") : NULL;
        if (fp != NULL) {
            fseek(fp, 0, SEEK_END);
            long fsize = ftell(fp);
            rewind(fp);
            char *body = malloc(fsize);
            fread(body, 1, fsize, fp);
            fclose(fp);
            char hdr[512];
            int hlen = snprintf(hdr, sizeof(hdr),
                "HTTP/1.1 200 OK\r\nContent-Type: text/csv\r\nContent-Disposition: attachment; filename=\"%s\"\r\nContent-Length: %ld\r\nConnection: close\r\n\r\n",
                req_file, fsize);
            write(client_fd, hdr, hlen);
            write(client_fd, body, fsize);
            free(body);
        } else {
            const char *nf = "HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\nConnection: close\r\n\r\nFile not found.";
            write(client_fd, nf, strlen(nf));
        }
        close(client_fd);
    }
    return NULL;
}

int main() {
    setvbuf(stdout, NULL, _IONBF, 0);
    pthread_t th;
    pthread_create(&th, NULL, csvDownloadServer, NULL);
    pthread_detach(th);

    int choice, id;
    char name[50], rev[10], status[20];
    float cost;

    while (1) {
        printf("\n=== Mini PLM: Engineering Part & Lifecycle Tracker ===\n1. Add Part\n2. View Parts\n3. Update Part\n4. Sort by Cost\n5. Export CSV\n6. Exit\nEnter choice: ");
        if (scanf("%d", &choice) != 1) { clearInputBuffer(); continue; }
        clearInputBuffer();

        if (choice == 1) {
            printf("Enter Part ID: ");
            while (scanf("%d", &id) != 1) { printf("Numbers only: "); clearInputBuffer(); }
            clearInputBuffer();
            printf("Enter Part Name: "); fgets(name, sizeof(name), stdin); name[strcspn(name, "\r\n")] = 0;
            printf("Enter Revision: "); fgets(rev, sizeof(rev), stdin); rev[strcspn(rev, "\r\n")] = 0;
            printf("Enter Status: "); fgets(status, sizeof(status), stdin); status[strcspn(status, "\r\n")] = 0;
            printf("Enter Unit Cost: ");
            while (scanf("%f", &cost) != 1) { printf("Number only: "); clearInputBuffer(); }
            clearInputBuffer();
            addPart(id, name, rev, status, cost);
            printf("[+] Part added.\n");
        } else if (choice == 2) {
            displayParts();
        } else if (choice == 3) {
            printf("Enter Part ID: ");
            while (scanf("%d", &id) != 1) { printf("Numbers only: "); clearInputBuffer(); }
            clearInputBuffer();
            printf("Enter New Status: "); fgets(status, sizeof(status), stdin); status[strcspn(status, "\r\n")] = 0;
            printf("Enter New Revision: "); fgets(rev, sizeof(rev), stdin); rev[strcspn(rev, "\r\n")] = 0;
            updatePartStatus(id, status, rev);
        } else if (choice == 4) {
            sortPartsByCost(); displayParts();
        } else if (choice == 5) {
            exportToCSV();
        } else if (choice == 6) {
            return 0;
        }
    }
}
