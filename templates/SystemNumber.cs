using Abp.Domain.Entities.Auditing;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class SystemNumber : FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
    {
        [MaxLength(100)]
        public string Name { get; set; }
        [MaxLength(20)]
        public string Prefix { get; set; }
        [MaxLength(20)]
        public string Suffix { get; set; }
        public long LastNo { get; set; }
        public int TenantId { get; set; }
    }
}
