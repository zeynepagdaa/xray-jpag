#include <stdio.h>
#include <stdlib.h>
#include <stdint.h> 
#include <string.h>

typedef struct {
    uint8_t marker;
    long offset;
    uint16_t length;
} SegmentInfo;


typedef struct {
    uint16_t width;
    uint16_t height;
    
    uint16_t jfif_x_density;
    uint16_t jfif_y_density;
    uint8_t density_unit; 

    char camera_make[256];
    char camera_model[256];
    char modify_date[256];
    char date_taken[256];
    char software[256];
    char label[256];
    
    uint16_t iso;
    uint32_t exp_num, exp_den;       
    uint32_t fnum_num, fnum_den;     
    uint32_t focal_num, focal_den;   

    char creator_tool[256];
    char metadata_date[256];

    char comment[1024];

    
    SegmentInfo segments[100];
    int segment_count;

    
    char iptc_keyword[256];

    int has_jfif;
    int has_exif;
    int has_xmp;
    int has_com;
    int has_sof;
    int has_icc;
    int has_iptc; 
    int has_iso;
    int has_exp;
    int has_fnum;
    int has_focal;
} JpegMetadata;



uint16_t read_u16(FILE *f, int is_little_endian) 
{
    uint8_t b[2];
    if (fread(b, 1, 2, f) != 2) return 0;
    return is_little_endian ? (b[1] << 8 | b[0]) : (b[0] << 8 | b[1]);
}

uint32_t read_u32(FILE *f, int is_little_endian) 
{
    uint8_t b[4];
    if (fread(b, 1, 4, f) != 4) return 0;
    return is_little_endian ? (b[3] << 24 | b[2] << 16 | b[1] << 8 | b[0]) 
                            : (b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]);
}

void read_rational(FILE *file, long base_offset, uint32_t val, int is_little, uint32_t *num, uint32_t *den) 
{
    long pos = ftell(file);
    fseek(file, base_offset + val, SEEK_SET);
    *num = read_u32(file, is_little);
    *den = read_u32(file, is_little);
    fseek(file, pos, SEEK_SET);
}

void parse_app13_iptc(FILE *file, uint16_t segment_length, JpegMetadata *meta) 
{
    uint16_t data_length = segment_length - 2;
    if (data_length <= 14) { fseek(file, data_length, SEEK_CUR); return; }

    char header[14];
    fread(header, 1, 14, file);
    
    
    if (strncmp(header, "Photoshop 3.0", 13) != 0) 
    {
        fseek(file, data_length - 14, SEEK_CUR);
        return;
    }

    meta->has_iptc = 1;
    long bytes_read = 14;

    while (bytes_read < data_length) 
    {
        uint8_t sig[2]; 
        if (fread(sig, 1, 2, file) != 2) break;
        bytes_read += 2;

        if (sig[0] != '8' || sig[1] != 'B') 
        {
            fseek(file, -1, SEEK_CUR);
            bytes_read -= 1;
            continue;
        }

        fseek(file, 2, SEEK_CUR); 
        uint16_t type = read_u16(file, 0); 
        bytes_read += 4;

        
        uint8_t name_len;
        fread(&name_len, 1, 1, file);
        bytes_read += 1;
        
        
        int pad = name_len % 2 == 0 ? 1 : 0; 
        fseek(file, name_len + pad, SEEK_CUR); 
        bytes_read += name_len + pad;

        uint32_t size = read_u32(file, 0); 
        bytes_read += 4;

        if (type == 0x0404) 
        { 
            long iptc_end = ftell(file) + size;
            while (ftell(file) < iptc_end) 
            {
                uint8_t tag_marker;
                fread(&tag_marker, 1, 1, file);
                if (tag_marker != 0x1C) continue;

                uint8_t record, dataset;
                fread(&record, 1, 1, file);
                fread(&dataset, 1, 1, file);
                uint16_t val_size = read_u16(file, 0);

                
                if (record == 2 && (dataset == 25 || dataset == 5))
                 {
                    fread(meta->iptc_keyword, 1, val_size < 256 ? val_size : 255, file);
                } 
                else 
                {
                    fseek(file, val_size, SEEK_CUR);
                }
            }
            fseek(file, iptc_end, SEEK_SET);
        } 
        else 
        {
            
            int size_pad = size % 2 != 0 ? 1 : 0;
            fseek(file, size + size_pad, SEEK_CUR);
        }
        bytes_read += size + (size % 2 != 0 ? 1 : 0);
    }
    
    
    long remaining = data_length - bytes_read;
    if (remaining > 0) fseek(file, remaining, SEEK_CUR);
}

void parse_sof(FILE *file, uint16_t segment_length, JpegMetadata *meta) 
{
    uint8_t precision;
    uint16_t height, width;
    
    fread(&precision, 1, 1, file);
    height = read_u16(file, 0); 
    width = read_u16(file, 0);
    
    meta->height = height;
    meta->width = width;
    meta->has_sof = 1;

    if (!meta->has_sof) 
    {
        meta->height = height;
        meta->width = width;
        meta->has_sof = 1;
    }
    
    
    fseek(file, segment_length - 2 - 5, SEEK_CUR);
}

void parse_app0(FILE *file, uint16_t segment_length, JpegMetadata *meta) {
    uint16_t data_length = segment_length - 2;
    if (data_length < 14) 
    { 
        fseek(file, data_length, SEEK_CUR); return;
    }

    uint8_t identifier[5];
    fread(identifier, 1, 5, file);

    if (strcmp((char*)identifier, "JFIF") != 0) 
    {
        fseek(file, data_length - 5, SEEK_CUR);
        return;
    }

    fseek(file, 2, SEEK_CUR); 
    fread(&meta->density_unit, 1, 1, file);
    meta->jfif_x_density = read_u16(file, 0);
    meta->jfif_y_density = read_u16(file, 0);
    meta->has_jfif = 1;

    fseek(file, data_length - 12, SEEK_CUR);
}

void parse_app1_exif(FILE *file, uint16_t segment_length, JpegMetadata *meta) {
    uint16_t data_length = segment_length - 2;
    uint8_t exif_header[6];
    fread(exif_header, 1, 6, file);

    long tiff_base_offset = ftell(file); 
    uint8_t endian[2];
    fread(endian, 1, 2, file);
    int is_little_endian = (endian[0] == 'I');
    
    read_u16(file, is_little_endian); 
    uint32_t first_ifd_offset = read_u32(file, is_little_endian);
    fseek(file, tiff_base_offset + first_ifd_offset, SEEK_SET);

    meta->has_exif = 1;
    uint32_t sub_ifd_offset = 0;

    uint16_t entries = read_u16(file, is_little_endian);
    for (int i = 0; i < entries; i++) 
    {
        uint16_t tag = read_u16(file, is_little_endian);
        uint16_t type = read_u16(file, is_little_endian);
        uint32_t count = read_u32(file, is_little_endian);
        uint32_t val = read_u32(file, is_little_endian);

        if (tag == 0x8769) sub_ifd_offset = val; 
        if (type == 2 && count > 0) 
        { 
            long pos = ftell(file);
            fseek(file, tiff_base_offset + val, SEEK_SET);
            char buf[256] = {0};
            fread(buf, 1, count < 256 ? count : 255, file);
            
            if (tag == 0x010F) strncpy(meta->camera_make, buf, 255);
            else if (tag == 0x0131) strncpy(meta->software, buf, 255);
            else if (tag == 0x0110) strncpy(meta->camera_model, buf, 255);
            else if (tag == 0x0132) strncpy(meta->modify_date, buf, 255);
            
            fseek(file, pos, SEEK_SET);
        }
    }

   
    if (sub_ifd_offset > 0) 
    {
        fseek(file, tiff_base_offset + sub_ifd_offset, SEEK_SET);
        uint16_t sub_entries = read_u16(file, is_little_endian);
        
        for (int i = 0; i < sub_entries; i++) 
        {
            uint16_t tag = read_u16(file, is_little_endian);
            uint16_t type = read_u16(file, is_little_endian);
            uint32_t count = read_u32(file, is_little_endian);
            uint32_t val = read_u32(file, is_little_endian);

            
            if (tag == 0x9003 && type == 2) 
            { 
                long pos = ftell(file);
                fseek(file, tiff_base_offset + val, SEEK_SET);
                fread(meta->date_taken, 1, count < 256 ? count : 255, file);
                fseek(file, pos, SEEK_SET);
            }
            
            else if (tag == 0x8827) 
            { 
                meta->iso = (uint16_t)val;
                meta->has_iso = 1;
            }
            
            else if (tag == 0x829A) 
            { 
                read_rational(file, tiff_base_offset, val, is_little_endian, &meta->exp_num, &meta->exp_den);
                meta->has_exp = 1;
            }
            
            else if (tag == 0x829D) 
            {
                read_rational(file, tiff_base_offset, val, is_little_endian, &meta->fnum_num, &meta->fnum_den);
                meta->has_fnum = 1;
            }
            
            else if (tag == 0x920A) 
            { 
                read_rational(file, tiff_base_offset, val, is_little_endian, &meta->focal_num, &meta->focal_den);
                meta->has_focal = 1;
            }
        }
    }
    fseek(file, tiff_base_offset + (data_length - 6), SEEK_SET);
}

void extract_xmp_value(const char *xmp_data, const char *tag, char *out_buffer, size_t max_len) {
    char *tag_pos = strstr(xmp_data, tag);
    if (tag_pos != NULL) {
        tag_pos += strlen(tag); 
        
        if (*tag_pos == '=' && *(tag_pos + 1) == '"') 
        { 
            tag_pos += 2; 
            char *end_quote = strchr(tag_pos, '"');
            if (end_quote && (size_t)(end_quote - tag_pos) < max_len) {
                strncpy(out_buffer, tag_pos, end_quote - tag_pos);
            }
        }
        else if (*tag_pos == '>') 
        { 
            tag_pos += 1; 
            char *end_tag = strchr(tag_pos, '<');
            if (end_tag && (size_t)(end_tag - tag_pos) < max_len) {
                strncpy(out_buffer, tag_pos, end_tag - tag_pos);
            }
        }
    }
}

void parse_app1_xmp(FILE *file, uint16_t segment_length, JpegMetadata *meta) {
    uint16_t data_length = segment_length - 2;
    char *xmp_data = (char *)calloc(data_length + 1, 1);
    if (!xmp_data) { fseek(file, data_length, SEEK_CUR); return; }

    fread(xmp_data, 1, data_length, file);
    meta->has_xmp = 1;

    
    char *xml_start = xmp_data + 29;

    
    if (strstr(xml_start, "CreatorTool")) 
        extract_xmp_value(xml_start, "CreatorTool", meta->creator_tool, 255);
        
    if (strstr(xml_start, "MetadataDate")) 
        extract_xmp_value(xml_start, "MetadataDate", meta->metadata_date, 255);

    free(xmp_data);
}

void parse_com(FILE *file, uint16_t segment_length, JpegMetadata *meta) {
    uint16_t data_length = segment_length - 2;
    if (data_length <= 0) return;

    meta->has_com = 1;
    size_t read_len = data_length < 1023 ? data_length : 1023;
    fread(meta->comment, 1, read_len, file);
    
    if (data_length > 1023) 
    {
        fseek(file, data_length - 1023, SEEK_CUR);
    }
}

void print_metadata(const char *filename, JpegMetadata *meta) {
    printf("File: %s\n\n", filename);

   printf("[Segments]\n");
    printf("%-20s %-12s %-10s\n", "Marker", "Offset", "Length");
    printf("---------------------------------------------\n");
    for (int i = 0; i < meta->segment_count; i++) {
        uint8_t m = meta->segments[i].marker;
        char name[30];
        
        if (m == 0xD8) strcpy(name, "SOI");
        else if (m == 0xE0) strcpy(name, "APP0 (JFIF)");
        else if (m == 0xE1) strcpy(name, "APP1 (EXIF/XMP)");
        else if (m == 0xE2) strcpy(name, "APP2 (ICC)");
        else if (m == 0xED) strcpy(name, "APP13 (IPTC)");
        else if (m == 0xFE) strcpy(name, "COM (Comment)");
        else if (m == 0xDB) strcpy(name, "DQT");
        else if (m == 0xC0) strcpy(name, "SOF0 (Baseline)");
        else if (m == 0xC2) strcpy(name, "SOF2 (Progressive)");
        else if (m == 0xC4) strcpy(name, "DHT");
        else if (m == 0xDA) strcpy(name, "SOS");
        else if (m == 0xD9) strcpy(name, "EOI");
        else sprintf(name, "Unknown (0x%02X)", m);

        
        if (m == 0xD8 || m == 0xD9 || m == 0xDA) {
            printf("%-20s 0x%08lX   N/A\n", name, meta->segments[i].offset);
        } else {
            printf("%-20s 0x%08lX   %u\n", name, meta->segments[i].offset, meta->segments[i].length);
        }
    }
    printf("\n");
    

    printf("[Basic JPEG Info]\n");
    if (meta->has_sof) 
    {
        printf("%-18s: %u\n", "Width", meta->width);
        printf("%-18s: %u\n", "Height", meta->height);
    } 
    else 
    {
        printf("%-18s: Not Available\n", "Width");
        printf("%-18s: Not Available\n", "Height");
    }
    
    if (meta->has_jfif) 
    {
        printf("%-18s: %u\n", "JFIF X Density", meta->jfif_x_density);
        printf("%-18s: %u\n", "JFIF Y Density", meta->jfif_y_density);
        printf("%-18s: %s\n", "Density Unit", meta->density_unit == 1 ? "dots per inch" : (meta->density_unit == 2 ? "dots per cm" : "None"));
    } 
    else 
    {
        printf("%-18s: Not Available\n", "JFIF X Density");
        printf("%-18s: Not Available\n", "JFIF Y Density");
        printf("%-18s: Not Available\n", "Density Unit");
    }
    printf("\n");

    printf("[EXIF]\n");
    if (meta->has_exif) 
    {
        printf("%-18s: %s\n", "Camera Make", strlen(meta->camera_make) ? meta->camera_make : "Not Available");
        printf("%-18s: %s\n", "Camera Model", strlen(meta->camera_model) ? meta->camera_model : "Not Available");
        printf("%-18s: %s\n", "Date Taken", strlen(meta->date_taken) ? meta->date_taken : "Not Available");
        printf("%-18s: %s\n", "Modify Date", strlen(meta->modify_date) ? meta->modify_date : "Not Available");
        printf("%-18s: %s\n", "Software", strlen(meta->software) ? meta->software : "Not Available");
        
        if (meta->has_iso) 
            printf("%-18s: %u\n", "ISO", meta->iso); else printf("%-18s: Not Available\n", "ISO");
        if (meta->has_exp && meta->exp_den > 0) 
            printf("%-18s: %u/%u\n", "Exposure Time", meta->exp_num, meta->exp_den); 
        else 
        {
            printf("%-18s: Not Available\n", "Exposure Time");
        }
        if (meta->has_fnum && meta->fnum_den > 0) 
        {
            float f = (float)meta->fnum_num / meta->fnum_den;
            printf("%-18s: %d,%d\n", "F Number", (int)f, (int)(f*10)%10);
        } 
        else printf("%-18s: Not Available\n", "F Number");

        if (meta->has_focal && meta->focal_den > 0) 
        {
            float f = (float)meta->focal_num / meta->focal_den;
            printf("%-18s: %d mm\n", "Focal Length", (int)f);
        } 
        else printf("%-18s: Not Available\n", "Focal Length");
        
    } else {
        printf("%-18s: Not Available\n", "Camera Make");
    }
    printf("\n");

    printf("[XMP]\n");
    if (meta->has_xmp) {
        printf("%-18s: %s\n", "Creator Tool", strlen(meta->creator_tool) ? meta->creator_tool : "Not Available");
        printf("%-18s: %s\n", "Metadata Date", strlen(meta->metadata_date) ? meta->metadata_date : "Not Available");
        printf("%-18s: %s\n", "Label", strlen(meta->label) ? meta->label : "Not Available");
    } 
    else 
    {
        printf("%-18s: Not Available\n", "Creator Tool");
        printf("%-18s: Not Available\n", "Metadata Date");
        printf("%-18s: Not Available\n", "Label");
    }
    printf("\n");

    printf("[IPTC]\n");
    if (meta->has_iptc && strlen(meta->iptc_keyword) > 0) 
    {
        printf("%-18s: %s\n", "Keyword/Title", meta->iptc_keyword);
    } 
    else 
    {
        printf("%-18s: Not Available\n", "Keyword/Title");
    }
    printf("\n");

    printf("[Comment]\n");
    if (meta->has_com && strlen(meta->comment) > 0) 
    {
        printf("%-18s: %s\n", "Text", meta->comment);
    } else 
    {
        printf("%-18s: Not Available\n", "Text");
    }
    printf("\n");

    printf("[ICC]\n");
    if (meta->has_icc) 
    {
        printf("%-18s: Present\n", "ICC Profile");
    } else 
    {
        printf("%-18s: Not Available\n", "ICC Profile");
    }
    printf("\n");
}

int main(int argc, char *argv[]) {
    if (argc != 2) 
    {
        printf("Kullanim: %s <input file>\n", argv[0]);
        return 1;
    }

    FILE *file = fopen(argv[1], "rb");
    if (!file)
     {
        printf("Hata: '%s' dosyasi acilamadi.\n", argv[1]);
        return 1;
    }

    uint8_t byte1, byte2;
    fread(&byte1, 1, 1, file);
    fread(&byte2, 1, 1, file);

    if (byte1 != 0xFF || byte2 != 0xD8)
     {
        printf("Hata: Bu gecerli bir JPEG dosyasi degil! (SOI bulunamadi)\n");
        fclose(file);
        return 1;
    }

    JpegMetadata meta;
    memset(&meta, 0, sizeof(JpegMetadata)); 

    
    meta.segments[meta.segment_count].marker = 0xD8;
    meta.segments[meta.segment_count].offset = 0;
    meta.segments[meta.segment_count].length = 0;
    meta.segment_count++;

    uint8_t byte;
    while (fread(&byte, 1, 1, file) == 1) 
    {
        if (byte == 0xFF) {
            uint8_t marker;
            if (fread(&marker, 1, 1, file) != 1) break; 
            while (marker == 0xFF) { if (fread(&marker, 1, 1, file) != 1) break; }

            if (marker == 0x00 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) continue;
            
            
            long marker_offset = ftell(file) - 2;

            if (marker == 0xD9) 
            { 
                if (meta.segment_count < 100) 
                {
                    meta.segments[meta.segment_count].marker = marker;
                    meta.segments[meta.segment_count].offset = marker_offset;
                    meta.segments[meta.segment_count].length = 0;
                    meta.segment_count++;
                }
                break;
            }

            if (marker == 0xDA) 
            { 
                if (meta.segment_count < 100) 
                {
                    meta.segments[meta.segment_count].marker = marker;
                    meta.segments[meta.segment_count].offset = marker_offset;
                    meta.segments[meta.segment_count].length = 0;
                    meta.segment_count++;
                }
                break; 
            }

            uint16_t segment_length = read_u16(file, 0);

            
            if (meta.segment_count < 100) 
            {
                meta.segments[meta.segment_count].marker = marker;
                meta.segments[meta.segment_count].offset = marker_offset;
                meta.segments[meta.segment_count].length = segment_length;
                meta.segment_count++;
            }

            if (marker == 0xE0) 
            { 
                parse_app0(file, segment_length, &meta);
            } 
            else if (marker == 0xE1) 
            { 
                long current_pos = ftell(file); 
                char header[30] = {0};
                size_t read_bytes = fread(header, 1, 29, file);
                fseek(file, current_pos, SEEK_SET);

                if (read_bytes >= 6 && strncmp(header, "Exif\0\0", 6) == 0) {
                    parse_app1_exif(file, segment_length, &meta); 
                } 
                else if (read_bytes >= 28 && strncmp(header, "http://ns.adobe.com/xap/1.0/", 28) == 0) {
                    parse_app1_xmp(file, segment_length, &meta); 
                } 
                else {
                    fseek(file, segment_length - 2, SEEK_CUR);
                }
            }
            else if (marker == 0xE2) 
            { 
                long current_pos = ftell(file);
                char header[12] = {0};
                fread(header, 1, 11, file);
                if (strncmp(header, "ICC_PROFILE", 11) == 0) {
                    meta.has_icc = 1;
                }
                fseek(file, current_pos + segment_length - 2, SEEK_SET);
            }
            else if (marker == 0xED) 
            { 
                parse_app13_iptc(file, segment_length, &meta);
            }
            else if (marker == 0xFE) 
            { 
                parse_com(file, segment_length, &meta);
            }
            else if (marker == 0xC0 || marker == 0xC2) 
            { 
                parse_sof(file, segment_length, &meta);
            }
            else {
                fseek(file, segment_length - 2, SEEK_CUR); 
            }
        }
    }
    
    fclose(file);
    
    
    print_metadata(argv[1], &meta);
    
    return 0;
}